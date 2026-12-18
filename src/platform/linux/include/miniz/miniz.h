// On Linux, miniz's inflate maps onto zlib, which every distribution already has. DDM builds miniz from
// third_party on Windows; on Linux zlib1g is a dependency of practically everything, so there is nothing to
// vendor. Only the inflate side is mapped here, which is what src/core reads resources with.
#pragma once
#include <zlib.h>
#define mz_stream z_stream
#define mz_inflateInit2 inflateInit2
#define mz_inflate inflate
#define mz_inflateEnd inflateEnd
#define mz_deflateInit2 deflateInit2
#define mz_deflate deflate
#define mz_deflateEnd deflateEnd
#define MZ_DEFAULT_WINDOW_BITS MAX_WBITS
#define MZ_OK Z_OK
#define MZ_STREAM_END Z_STREAM_END
#define MZ_FINISH Z_FINISH
#define MZ_NO_FLUSH Z_NO_FLUSH
#define MZ_DEFAULT_COMPRESSION Z_DEFAULT_COMPRESSION
#define MZ_DEFLATED Z_DEFLATED
#define mz_crc32 crc32
#define MZ_CRC32_INIT 0
typedef unsigned long mz_ulong;
