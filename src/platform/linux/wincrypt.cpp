// The Windows CNG (BCrypt) calls src/core/crypto.cpp makes, on Mbed TLS.
//
// Why the API and not the file: crypto.cpp is where DDM checks the signature on update.json, on sites.json
// and on DDM.exe.sig, and where it decrypts MEGA's files. Writing a second copy of that logic for Linux
// would mean two implementations of signature verification that could drift apart - exactly the kind of code
// that must not have two versions. So crypto.cpp stays byte-identical on both platforms and the dozen CNG
// calls underneath it are implemented here instead, on Mbed TLS, which DDM already depends on for TLS.
//
// Only what crypto.cpp uses is here: SHA-256, SHA-1, MD5, HMAC of those, AES-256-CBC, RSA PKCS#1 v1.5
// signature verification, and random bytes.
#include "../winapi.hpp"

#include <mbedtls/aes.h>
#include <mbedtls/version.h>
#include <mbedtls/bignum.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/md.h>
#include <mbedtls/rsa.h>

#include <cstring>
#include <mutex>
#include <string>
#include <vector>

// Mbed TLS changed its RSA API in 3.0: the context fields became private and the padding moved out of
// mbedtls_rsa_init. Ubuntu 24.04 and Debian ship 2.28, Fedora 40+ and Arch ship 3.x, and DDM has to build on
// all of them, so both spellings are here rather than one distribution being left out.
#if MBEDTLS_VERSION_MAJOR >= 3
#define DDM_MBEDTLS_3 1
#else
#define DDM_MBEDTLS_3 0
#endif

namespace {

struct Alg {
    static constexpr uint32_t kTag = 0x414C4721u;   // 'ALG!'
    uint32_t tag = kTag;
    std::string name;
    bool hmac = false;
    std::string chaining;
};

struct Hash {
    static constexpr uint32_t kTag = 0x48415348u;   // 'HASH'
    uint32_t tag = kTag;
    mbedtls_md_context_t ctx{};
    const mbedtls_md_info_t* info = nullptr;
    bool started = false;
    ~Hash() { mbedtls_md_free(&ctx); }
};

struct Key {
    static constexpr uint32_t kTag = 0x4B455921u;   // 'KEY!'
    uint32_t tag = kTag;
    bool rsa = false;
    mbedtls_rsa_context rsaCtx{};
    std::vector<unsigned char> aesKey;
    std::string chaining;
    ~Key() { if (rsa) mbedtls_rsa_free(&rsaCtx); }
};

const mbedtls_md_info_t* mdFor(const std::string& name) {
    if (name == "SHA256") return mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (name == "SHA1") return mbedtls_md_info_from_type(MBEDTLS_MD_SHA1);
    if (name == "MD5") return mbedtls_md_info_from_type(MBEDTLS_MD_MD5);
    if (name == "SHA384") return mbedtls_md_info_from_type(MBEDTLS_MD_SHA384);
    if (name == "SHA512") return mbedtls_md_info_from_type(MBEDTLS_MD_SHA512);
    return nullptr;
}

std::string wideToAscii(LPCWSTR w) {
    std::string s;
    for (; w && *w; w++) s.push_back((char)(*w < 0x80 ? *w : '?'));
    return s;
}

template <class T>
T* tagged(void* h) {
    if (!h || (uintptr_t)h <= 0x10000) return nullptr;
    auto* p = (T*)h;
    return p->tag == T::kTag ? p : nullptr;
}

} // namespace

// ----------------------------------------------------------------- algorithms
NTSTATUS BCryptOpenAlgorithmProvider(BCRYPT_ALG_HANDLE* alg, LPCWSTR id, LPCWSTR, ULONG flags) {
    if (!alg) return STATUS_INVALID_PARAMETER;
    std::string name = wideToAscii(id);
    if (name != "RSA" && name != "AES" && !mdFor(name)) return STATUS_NOT_SUPPORTED;
    auto* a = new Alg();
    a->name = name;
    a->hmac = (flags & BCRYPT_ALG_HANDLE_HMAC_FLAG) != 0;
    *alg = (BCRYPT_ALG_HANDLE)a;
    return STATUS_SUCCESS;
}

NTSTATUS BCryptCloseAlgorithmProvider(BCRYPT_ALG_HANDLE alg, ULONG) {
    auto* a = tagged<Alg>(alg);
    if (!a) return STATUS_INVALID_HANDLE;
    delete a;
    return STATUS_SUCCESS;
}

NTSTATUS BCryptGetProperty(BCRYPT_HANDLE h, LPCWSTR prop, PUCHAR out, ULONG outSize, ULONG* written, ULONG) {
    std::string name = wideToAscii(prop);
    if (name != "HashDigestLength") return STATUS_NOT_SUPPORTED;
    const mbedtls_md_info_t* info = nullptr;
    if (auto* a = tagged<Alg>(h)) info = mdFor(a->name);
    else if (auto* hs = tagged<Hash>(h)) info = hs->info;
    if (!info) return STATUS_INVALID_HANDLE;
    DWORD len = mbedtls_md_get_size(info);
    if (written) *written = sizeof(DWORD);
    if (!out || outSize < sizeof(DWORD)) return STATUS_BUFFER_TOO_SMALL;
    ::memcpy(out, &len, sizeof len);
    return STATUS_SUCCESS;
}

NTSTATUS BCryptSetProperty(BCRYPT_HANDLE h, LPCWSTR prop, PUCHAR value, ULONG, ULONG) {
    std::string name = wideToAscii(prop);
    if (name != "ChainingMode") return STATUS_NOT_SUPPORTED;
    std::string mode = wideToAscii((LPCWSTR)value);
    if (mode != "ChainingModeCBC") return STATUS_NOT_SUPPORTED;   // CBC is the only mode crypto.cpp asks for
    if (auto* a = tagged<Alg>(h)) { a->chaining = mode; return STATUS_SUCCESS; }
    if (auto* k = tagged<Key>(h)) { k->chaining = mode; return STATUS_SUCCESS; }
    return STATUS_INVALID_HANDLE;
}

// ----------------------------------------------------------------- hashing, with or without a key
NTSTATUS BCryptCreateHash(BCRYPT_ALG_HANDLE alg, BCRYPT_HASH_HANDLE* out, PUCHAR, ULONG, PUCHAR secret,
                          ULONG secretLen, ULONG) {
    auto* a = tagged<Alg>(alg);
    if (!a || !out) return STATUS_INVALID_HANDLE;
    const mbedtls_md_info_t* info = mdFor(a->name);
    if (!info) return STATUS_NOT_SUPPORTED;
    auto* h = new Hash();
    h->info = info;
    mbedtls_md_init(&h->ctx);
    if (mbedtls_md_setup(&h->ctx, info, a->hmac ? 1 : 0) != 0) { delete h; return STATUS_INTERNAL_ERROR; }
    int rc = a->hmac ? mbedtls_md_hmac_starts(&h->ctx, secret, secretLen) : mbedtls_md_starts(&h->ctx);
    if (rc != 0) { delete h; return STATUS_INTERNAL_ERROR; }
    h->started = a->hmac;
    *out = (BCRYPT_HASH_HANDLE)h;
    return STATUS_SUCCESS;
}

NTSTATUS BCryptHashData(BCRYPT_HASH_HANDLE handle, PUCHAR data, ULONG len, ULONG) {
    auto* h = tagged<Hash>(handle);
    if (!h) return STATUS_INVALID_HANDLE;
    int rc = h->started ? mbedtls_md_hmac_update(&h->ctx, data, len) : mbedtls_md_update(&h->ctx, data, len);
    return rc == 0 ? STATUS_SUCCESS : STATUS_INTERNAL_ERROR;
}

NTSTATUS BCryptFinishHash(BCRYPT_HASH_HANDLE handle, PUCHAR out, ULONG outLen, ULONG) {
    auto* h = tagged<Hash>(handle);
    if (!h || !out) return STATUS_INVALID_HANDLE;
    if (outLen < mbedtls_md_get_size(h->info)) return STATUS_BUFFER_TOO_SMALL;
    int rc = h->started ? mbedtls_md_hmac_finish(&h->ctx, out) : mbedtls_md_finish(&h->ctx, out);
    return rc == 0 ? STATUS_SUCCESS : STATUS_INTERNAL_ERROR;
}

NTSTATUS BCryptDestroyHash(BCRYPT_HASH_HANDLE handle) {
    auto* h = tagged<Hash>(handle);
    if (!h) return STATUS_INVALID_HANDLE;
    delete h;
    return STATUS_SUCCESS;
}

// ----------------------------------------------------------------- AES
NTSTATUS BCryptGenerateSymmetricKey(BCRYPT_ALG_HANDLE alg, BCRYPT_KEY_HANDLE* out, PUCHAR, ULONG,
                                    PUCHAR secret, ULONG secretLen, ULONG) {
    auto* a = tagged<Alg>(alg);
    if (!a || !out || a->name != "AES") return STATUS_INVALID_HANDLE;
    if (secretLen != 16 && secretLen != 24 && secretLen != 32) return STATUS_INVALID_PARAMETER;
    auto* k = new Key();
    k->aesKey.assign(secret, secret + secretLen);
    k->chaining = a->chaining;
    *out = (BCRYPT_KEY_HANDLE)k;
    return STATUS_SUCCESS;
}

namespace {

// AES-CBC both ways, with PKCS#7 padding when BCRYPT_BLOCK_PADDING says so - the same thing CNG does.
NTSTATUS aesCbc(Key* k, bool encrypt, PUCHAR in, ULONG inLen, PUCHAR iv, ULONG ivLen, PUCHAR out,
                ULONG outSize, ULONG* written, ULONG flags) {
    if (!k || k->aesKey.empty()) return STATUS_INVALID_HANDLE;
    if (!iv || ivLen != 16) return STATUS_INVALID_PARAMETER;
    bool pad = (flags & BCRYPT_BLOCK_PADDING) != 0;

    std::vector<unsigned char> buf;
    if (encrypt) {
        buf.assign(in, in + inLen);
        if (pad) {
            unsigned char n = (unsigned char)(16 - (buf.size() % 16));
            buf.insert(buf.end(), n, n);
        } else if (buf.size() % 16) return STATUS_INVALID_PARAMETER;
    } else {
        if (inLen % 16) return STATUS_INVALID_PARAMETER;
        buf.assign(in, in + inLen);
    }

    if (!out) { if (written) *written = (ULONG)buf.size(); return STATUS_SUCCESS; }
    if (outSize < buf.size()) { if (written) *written = (ULONG)buf.size(); return STATUS_BUFFER_TOO_SMALL; }

    mbedtls_aes_context ctx;
    mbedtls_aes_init(&ctx);
    int rc = encrypt ? mbedtls_aes_setkey_enc(&ctx, k->aesKey.data(), (unsigned)k->aesKey.size() * 8)
                     : mbedtls_aes_setkey_dec(&ctx, k->aesKey.data(), (unsigned)k->aesKey.size() * 8);
    if (rc == 0 && !buf.empty()) {
        unsigned char ivCopy[16];
        ::memcpy(ivCopy, iv, 16);           // CNG updates the caller's IV; mbedtls would too, so copy it
        rc = mbedtls_aes_crypt_cbc(&ctx, encrypt ? MBEDTLS_AES_ENCRYPT : MBEDTLS_AES_DECRYPT, buf.size(),
                                   ivCopy, buf.data(), out);
        ::memcpy(iv, ivCopy, 16);
    }
    mbedtls_aes_free(&ctx);
    if (rc != 0) return STATUS_INTERNAL_ERROR;

    size_t produced = buf.size();
    if (!encrypt && pad) {                  // strip PKCS#7, rejecting anything malformed
        if (produced == 0) return STATUS_INVALID_PARAMETER;
        unsigned char n = out[produced - 1];
        if (n == 0 || n > 16 || n > produced) return STATUS_INVALID_PARAMETER;
        for (unsigned char i = 0; i < n; i++)
            if (out[produced - 1 - i] != n) return STATUS_INVALID_PARAMETER;
        produced -= n;
    }
    if (written) *written = (ULONG)produced;
    return STATUS_SUCCESS;
}

} // namespace

NTSTATUS BCryptEncrypt(BCRYPT_KEY_HANDLE key, PUCHAR in, ULONG inLen, VOID* padInfo, PUCHAR iv, ULONG ivLen,
                       PUCHAR out, ULONG outSize, ULONG* written, ULONG flags) {
    (void)padInfo;
    return aesCbc(tagged<Key>(key), true, in, inLen, iv, ivLen, out, outSize, written, flags);
}

NTSTATUS BCryptDecrypt(BCRYPT_KEY_HANDLE key, PUCHAR in, ULONG inLen, VOID* padInfo, PUCHAR iv, ULONG ivLen,
                       PUCHAR out, ULONG outSize, ULONG* written, ULONG flags) {
    (void)padInfo;
    return aesCbc(tagged<Key>(key), false, in, inLen, iv, ivLen, out, outSize, written, flags);
}

NTSTATUS BCryptDestroyKey(BCRYPT_KEY_HANDLE key) {
    auto* k = tagged<Key>(key);
    if (!k) return STATUS_INVALID_HANDLE;
    delete k;
    return STATUS_SUCCESS;
}

// ----------------------------------------------------------------- RSA signature verification
//
// The blob is CNG's BCRYPT_RSAKEY_BLOB: the header, then the public exponent, then the modulus, both
// big-endian. DDM's own public key arrives in this shape, so it is read here rather than reshaped upstream.
NTSTATUS BCryptImportKeyPair(BCRYPT_ALG_HANDLE alg, BCRYPT_KEY_HANDLE, LPCWSTR type, BCRYPT_KEY_HANDLE* out,
                             PUCHAR blob, ULONG blobLen, ULONG) {
    auto* a = tagged<Alg>(alg);
    if (!a || !out || a->name != "RSA") return STATUS_INVALID_HANDLE;
    if (wideToAscii(type) != "RSAPUBLICBLOB") return STATUS_NOT_SUPPORTED;
    if (!blob || blobLen < sizeof(BCRYPT_RSAKEY_BLOB)) return STATUS_INVALID_PARAMETER;

    auto* hdr = (BCRYPT_RSAKEY_BLOB*)blob;
    if (hdr->Magic != BCRYPT_RSAPUBLIC_MAGIC) return STATUS_INVALID_PARAMETER;
    // Checked apart and against the total, so a damaged or hostile blob cannot read past the buffer
    if (hdr->cbPublicExp == 0 || hdr->cbModulus == 0) return STATUS_INVALID_PARAMETER;
    if (hdr->cbPublicExp > blobLen || hdr->cbModulus > blobLen) return STATUS_INVALID_PARAMETER;
    size_t need = sizeof(BCRYPT_RSAKEY_BLOB) + (size_t)hdr->cbPublicExp + hdr->cbModulus;
    if (need > blobLen) return STATUS_INVALID_PARAMETER;

    const unsigned char* exp = blob + sizeof(BCRYPT_RSAKEY_BLOB);
    const unsigned char* mod = exp + hdr->cbPublicExp;

    auto* k = new Key();
    k->rsa = true;
#if DDM_MBEDTLS_3
    mbedtls_rsa_init(&k->rsaCtx);
    mbedtls_rsa_set_padding(&k->rsaCtx, MBEDTLS_RSA_PKCS_V15, MBEDTLS_MD_SHA256);
    int rc = mbedtls_rsa_import_raw(&k->rsaCtx, mod, hdr->cbModulus, nullptr, 0, nullptr, 0, nullptr, 0,
                                    exp, hdr->cbPublicExp);
    if (rc == 0) rc = mbedtls_rsa_complete(&k->rsaCtx);
    if (rc == 0) rc = mbedtls_rsa_check_pubkey(&k->rsaCtx);
#else
    mbedtls_rsa_init(&k->rsaCtx, MBEDTLS_RSA_PKCS_V15, MBEDTLS_MD_SHA256);
    int rc = mbedtls_mpi_read_binary(&k->rsaCtx.N, mod, hdr->cbModulus);
    if (rc == 0) rc = mbedtls_mpi_read_binary(&k->rsaCtx.E, exp, hdr->cbPublicExp);
    if (rc == 0) {
        k->rsaCtx.len = mbedtls_mpi_size(&k->rsaCtx.N);
        rc = mbedtls_rsa_check_pubkey(&k->rsaCtx);
    }
#endif
    if (rc != 0) { delete k; return STATUS_INVALID_PARAMETER; }
    *out = (BCRYPT_KEY_HANDLE)k;
    return STATUS_SUCCESS;
}

NTSTATUS BCryptVerifySignature(BCRYPT_KEY_HANDLE key, VOID* padInfo, PUCHAR hash, ULONG hashLen,
                               PUCHAR sig, ULONG sigLen, ULONG flags) {
    auto* k = tagged<Key>(key);
    if (!k || !k->rsa || !hash || !sig) return STATUS_INVALID_HANDLE;
    if (!(flags & BCRYPT_PAD_PKCS1)) return STATUS_NOT_SUPPORTED;

    mbedtls_md_type_t md = MBEDTLS_MD_SHA256;
    if (padInfo) {                                   // which digest the signature is over
        auto* info = (BCRYPT_PKCS1_PADDING_INFO*)padInfo;
        std::string name = wideToAscii(info->pszAlgId);
        if (name == "SHA1") md = MBEDTLS_MD_SHA1;
        else if (name == "SHA384") md = MBEDTLS_MD_SHA384;
        else if (name == "SHA512") md = MBEDTLS_MD_SHA512;
        else if (name != "SHA256") return STATUS_NOT_SUPPORTED;
    }
    if (sigLen != mbedtls_rsa_get_len(&k->rsaCtx)) return STATUS_INVALID_SIGNATURE;

#if DDM_MBEDTLS_3
    int rc = mbedtls_rsa_pkcs1_verify(&k->rsaCtx, md, hashLen, hash, sig);
#else
    int rc = mbedtls_rsa_pkcs1_verify(&k->rsaCtx, nullptr, nullptr, MBEDTLS_RSA_PUBLIC, md, hashLen, hash, sig);
#endif
    return rc == 0 ? STATUS_SUCCESS : STATUS_INVALID_SIGNATURE;
}

// ----------------------------------------------------------------- random
NTSTATUS BCryptGenRandom(BCRYPT_ALG_HANDLE, PUCHAR out, ULONG len, ULONG) {
    if (!out) return STATUS_INVALID_PARAMETER;
    static std::mutex mu;
    static mbedtls_entropy_context entropy;
    static mbedtls_ctr_drbg_context drbg;
    static bool ready = false;
    std::lock_guard<std::mutex> g(mu);
    if (!ready) {
        mbedtls_entropy_init(&entropy);
        mbedtls_ctr_drbg_init(&drbg);
        const char* tag = "ddm";
        if (mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, (const unsigned char*)tag, 3) != 0)
            return STATUS_INTERNAL_ERROR;
        ready = true;
    }
    return mbedtls_ctr_drbg_random(&drbg, out, len) == 0 ? STATUS_SUCCESS : STATUS_INTERNAL_ERROR;
}
