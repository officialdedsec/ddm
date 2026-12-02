// What kind of link is this (file, magnet, torrent, MEGA, video page, web page), and Google Drive file links.
#pragma once
#include <map>
#include <string>

namespace ddm {
namespace links {

enum class Type { DirectFile, Magnet, TorrentFile, Mega, Video, Web };

Type classify(const std::string& url);
std::string magnetName(const std::string& uri);

bool isDrive(const std::string& url);
// The direct download address of a Drive file (follows the "can't scan this large file" page). Network.
// The file itself, past Google Drive's warning page. When Drive won't hand the file over at all (its daily
// limit, no permission, signed-out, deleted) `why` is filled in and the address is returned unchanged, so the
// download fails with that reason instead of saving Drive's web page under the file's name.
std::string resolveDrive(const std::string& url, const std::string& cookies, std::string* why = nullptr);

// The address resolveDrive found for this file is spent (the download it was meant for failed): look again.
void forgetDrive(const std::string& url);

} // namespace links
} // namespace ddm
