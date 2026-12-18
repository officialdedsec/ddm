# What's new in DDM

## 4.5.6 — December 2026
**`Play while downloading` now actually appears on a stream**
- It was added in 4.5.4 and never showed up, because it looked for the pieces in the wrong place. `fetch()`
  writes them to `<name>.stream0.<ext>.pieces` where the extension is the stream's own — `.ts` for almost
  every HLS — while the menu looked under the extension of the finished video, `.mp4`. Two different folders,
  so it found nothing and quietly offered nothing
- The pieces folder that is actually on disk is now found by looking, whatever container the stream uses
  (`.ts`, `.m4s`, `.mp4`, `.aac`), in the parts folder or beside the video
- The type sent to the player comes from the same place, so a `.ts` stream is announced as `video/mp2t`
  rather than as the MP4 it will eventually become
- Checking whether anything can be played stops at the first piece instead of counting them all, so a
  right-click on a long film doesn't stat two thousand files

## 4.5.5 — December 2026
**A pasted stream link now downloads the stream, not the playlist**
- Pasting an `.m3u8` or `.mpd` link into `Add new download` saved what the link literally is: a text file of a few hundred bytes, finished in an instant. DDM only treated a pasted link as a video when the site it came from was one it recognised, and a stream's own playlist comes from a CDN that no list could name
- Now a link whose path ends in `.m3u8`, `.m3u` or `.mpd` is read as a stream and downloaded as one. The query is ignored, so the access tokens these links carry make no difference
- This is how the Cat-Catch extension and similar tools hand a stream to a download manager, and how anyone who finds a stream by hand passes it on. It is also the only way to try `Play while downloading` on a stream without going through a site

**Help**
- The `Play while downloading` topic now covers streams, what cannot be done while one is still arriving, and which players open a `.ts` address

## 4.5.4 — December 2026
**Remove image background now works at all**
- It never did. The network it needs was in the repository and named in `res/core.rc`, but `core.rc` is linked only into the test programs — `DDM.exe` is built from `res/ddm.rc`, which never mentioned it. So `FindResourceW("DDMBGNET")` found nothing and the tool said the remover was missing from this copy of DDM and to reinstall, which could never have helped. The tests passed the whole time because the test program *did* have the network
- Fixed by naming it in `res/ddm.rc` beside the certificate bundle, which is there for the same reason. Verified by reading DDM.exe's own resource directory: `DDMBGNET`, 4,511,963 bytes, byte-identical to `res/u2netp.ddmn`, header reading exactly as `bgremove.cpp` reads it. DDM.exe grows by 4.5 MB, which is what the feature costs
- A `.gitattributes` now marks every binary in the repository as binary, so a clone on Windows with `core.autocrlf` on can't quietly rewrite the network, the country table, the flags or the certificates

**Play while downloading now works for streams (HLS and DASH)**
- Asked for by a user who downloads anime over a 300 KB/s line and would rather start watching than wait. Until now a stream could only be played once finished
- A stream arrives in pieces and DDM joins them with nothing added, so the pieces already on disk, read from the start with no gap, are byte for byte the beginning of the finished video. DDM sends them to the player one after another and keeps sending as more arrive
- Pieces don't arrive in order, so what plays is the unbroken run from the first one: a piece still missing in the middle holds playback there instead of being skipped
- No seeking while a stream is still arriving, and no promised length — the finished size isn't known, and a length DDM couldn't deliver would cut the player off mid-video. It is sent the way live streams are sent, which is why it can keep growing
- Playing ends when the download does, because DDM then makes the final MP4; open that file to watch it through
- Checked against a real 30-second HLS stream: a player connected when a single piece was on disk and received all fifteen — the full duration, both streams, decoding end to end, byte-identical to the finished join. Also checked with a gap filling in late, with the player walking away early, and with the download finishing under it

## 4.5.3 — December 2026
**Deleting a download asks where the file should go**
- Removing a download together with its file always sent the file to the Recycle Bin. A user asked for the choice, so DDM now asks: **Move it to the Recycle Bin**, or **Delete it permanently, right now**. The question appears in the middle of the window it belongs to, not in a corner of the screen
- Whichever you pick becomes the one selected next time. Tick **Remember my choice and stop asking** and DDM stops asking and just does it — Options → General has both settings if you change your mind
- It covers every way a downloaded file is deleted: ordinary downloads, MEGA, torrents (data and the .torrent file), "Delete only the data", and the data a Restart throws away. Restarting doesn't ask a second time; it follows the choice you last made
- A permanent delete that the shell refuses (a read-only file, a file the Recycle Bin won't take) is then removed directly, so "permanently" means permanently

**The download window shows which country the server is in**
- The progress window has a new **Server** row, under Resume capability: the flag, the country, and the host the data is arriving from. It updates as the download moves between addresses
- The country is worked out **on your PC**, from a table inside DDM.exe. No address you connect to and nothing you download is sent anywhere to be looked up, and it works with no connection at all. The table is the public-domain `server-country` data set (Open Data Commons PDDL 1.0), built for locating servers rather than people
- IPv4 is exact. IPv6 is read to a /64, which answers all but about 2% of its ranges
- Flags are drawn by DDM, not fetched, so nothing third-party ships in the repository. 81 countries have one. A country whose flag is a coat of arms, an emblem, an animal, a map or writing shows a globe instead of a wrong flag drawn out of rectangles
- It costs 550 KB in the installer and about 2 MB of memory, and only once a download window is actually opened

## 4.5.2 — December 2026
**Bilibili videos download again**
- Asking for "everything from here to the end" is the ordinary way to begin a download, and almost every server answers it. Bilibili's video servers refuse it with a 403 and serve only a range that names where to stop. DDM asked the ordinary way, so every Bilibili video stopped at `Connecting…`, tried six fresh addresses, and gave up with "Access denied"
- Bilibili is now asked eight megabytes at a time, and asked again for the next stretch. Measured against its own servers: a named stretch comes back with the video, an open-ended one comes back 403, every time
- **Bilibili downloads can be paused and continued**, and still use every connection, because its servers serve a stretch from the middle just as happily as one from the start
- This is the same fault Google Drive had in 4.4.4, on a different site. Nothing else changed: everywhere else still begins a download the ordinary way

## 4.5.1 — December 2026
**Sites that only offer one quality work again while the video is playing**
- 4.4.8 began reading a video's qualities while an advert was still running, and held back what the player itself was loaded with so an advert could never be mistaken for the video. That holding back was applied to a click as well, not only to the reading ahead — and on a site DDM can't read, the player's own address is the only thing there is to offer. So those sites showed their quality before the video started and nothing once it was playing
- A click now gets the player's address as it always did. The holding back stays where it belongs: on the reading ahead, which is the only thing that happens while an advert is running. The button still waits for the advert, so by the time anyone clicks, the player holds the real video

**A refused download says so instead of sitting on "Connecting…"**
- When a server turns a download away, DDM asks the page for a fresh address and tries again — up to six times. None of that was written down anywhere, so a download being refused over and over looked frozen, with nothing in the log to say what the server had actually answered
- The log now records what came back: the site, the answer it gave, and how many fresh addresses have been tried. Only the first few in a row, so a long retry can't fill the log

## 4.5.0 — December 2026
**Fast downloads are shown in MB/s**
- Past a thousand kilobytes a second the speed turns into megabytes: `1.5 MB/s` rather than `1,536.0 KB/s`. Below that it reads in kilobytes exactly as before
- Everywhere the speed appears follows the same rule — the download window, the list, the tray panel and the tooltip

**The download window opens at the size you left it**
- Drag the window to the size you like and it opens that way from then on, for every download, and after DDM or the PC has been restarted
- The two states are remembered separately: the window with the details showing and the same window without them are different shapes, and they are kept at whatever size you gave each. Collapsing the details no longer throws away the size you chose
- Maximising isn't mistaken for a choice, and the window is never remembered smaller than it needs to be to show its buttons

## 4.4.9 — December 2026
**Videos from sites that serve them from a program's address**
- Some sites hand their videos out from an address like `player.php` or `get_file.cgi`. DDM took the ending of that address at its word, so the only quality on offer read `Original · PHP · size unknown` — which told you nothing and saved the file with the wrong ending
- DDM now believes an address's ending only when it is one a video or sound really comes in. Otherwise it uses what the browser was told the file is, and falls back to mp4. The same look-up gives the file's size when the browser was told that too, so the quality reads `Original · MP4 · 712 MB`
- The file itself downloads exactly as before. This is about naming it correctly

## 4.4.8 — December 2026
**The qualities are usually already there when you click**
- DDM has always read a video's qualities ahead of the click, so the list opens at once. On YouTube it almost never got the chance: while an advert plays, the player is marked as showing an advert, and DDM waited for that to finish before reading anything. By the time the advert ended you were often already clicking — so you watched `Getting the video's qualities…` instead of the list
- Reading ahead no longer waits for the advert. It starts as soon as the player does, so the list is normally ready before you reach for the button
- The advert itself is never what gets read. Only the page's address is used while one is playing; the advert's own stream, length and size are held back until the real video is there. The button still waits for the advert to finish, as before
- Together with 4.4.7, which stopped DDM downloading a megabyte of page before every video, this is most of the wait gone

## 4.4.7 — December 2026
**YouTube qualities appear much faster**
- Before asking YouTube which qualities a video comes in, DDM downloaded the video's whole watch page — a megabyte or two of it — every single time. It needed almost nothing from it: YouTube's visitor id, which DDM keeps for six hours once it has one, and the video's own details, which YouTube's answer carries anyway
- That page is no longer fetched unless something actually wants it. The first video after DDM starts still fetches it once, to get the visitor id; every video after that skips it entirely, so DDM asks YouTube once instead of twice and sends a megabyte less across the wire each time
- If YouTube refuses every way of asking, DDM now reads the page and tries once more with the visitor id from it, rather than giving up a round trip early

## 4.4.6 — December 2026
**The download window remembers whether you had details showing**
- Expand or collapse `Show details` and that download's window opens the same way every time afterwards — when you reopen it, and after DDM or the PC has been restarted. Each download keeps its own
- A download you have never touched opens the way you last left a window, so the choice carries to new downloads without your having to set it again
- Downloads from before this version are not assumed to be either way: they follow the general choice until you tell one of them otherwise
- Unchanged: on a small screen, or with large text, details still start hidden when the window would not otherwise fit — Pause and Cancel have to stay reachable. That is about the screen, not your preference, and it doesn't overwrite it

## 4.4.5 — December 2026
**When YouTube won't answer DDM, DDM uses what your browser is playing**
- YouTube sometimes refuses DDM's own request and asks it to prove it isn't a robot. It does that to an address shared by many people, which is what a VPN, a company network or some mobile carriers look like. The video plays in your browser the whole time, so the refusal was DDM's problem and not yours
- The add-on already watched what the browser fetched. It now keeps YouTube's streams too — whole, rather than as the thousands of small pieces the player asks for — and when YouTube refuses DDM, DDM downloads exactly what your browser is playing, asking the way your browser asks. This is how the best-known download managers have always done it
- **This gets past nothing.** Your browser had to be allowed to play the video for there to be anything to find. A video it can't play leaves nothing behind, and DDM will still tell you so
- What you get is the quality you were watching. Pick 1080p in the player before you download and you get 1080p. This is why DDM still asks YouTube properly first — that way you get every quality and the exact titles — and only falls back when it is refused

**And if there is nothing to fall back on, DDM asks a different way**
- YouTube has several of its own apps and serves them all differently. If the first way DDM asks is refused and your browser hasn't played the video, DDM asks again as a living-room TV and then as the iPhone app, both of which YouTube still answers plainly
- These usually offer less choice, sometimes only 360p, so they really are a last resort rather than a preference
- **An age check stops all of this.** When YouTube says a video is for signed-in adults, DDM stops asking and tells you. Asking a different way until the question goes away is exactly what DDM won't do: that needs your own signed-in, age-confirmed account and nothing else

**Known limit, said plainly**
- YouTube is moving some videos to a way of serving them that has no plain address at all. When that is in use there is nothing for anybody to pick up, your browser included, and no download manager can take it. DDM says so rather than failing quietly

## 4.4.4 — December 2026
**Google Drive: the real reason, found at last**
- Drive hands its own web page to anything that asks for a file without saying where to stop, and hands over the file itself to anything that names a stretch of it. DDM asked the open-ended way — `bytes=0-` — on every fresh download, so Drive answered every big file with the page. That is the whole bug, and it had nothing to do with the confirmation page's one-use token, which is what 4.4.1, 4.4.2 and 4.4.3 each tried to fix
- DDM now asks Drive for eight megabytes at a time, and asks for the next stretch when one ends. The window that shows a file's size asks the same way, so it shows the file's real size instead of the two kilobytes of Drive's page
- **Drive downloads can be paused and continued.** Drive serves a stretch from the middle of a file quite happily, so a Drive download now survives a pause, a closed DDM or a restarted PC. Earlier versions said this wasn't possible; that was wrong, and the help has been corrected
- Drive downloads use one connection. Drive would allow several, but one gets the file reliably, and that matters more here
- The automatic second try added in 4.4.3 stays, as a safety net rather than a fix

## 4.4.3 — December 2026
**DDM no longer appears on screen when you log in**
- Windows starts DDM in the tray, and so does the browser helper when it can't reach a DDM that is still starting up. That second start found DDM already running and asked it to show itself — which is why the window was waiting for you at every login. A start meant for the tray now stays in the tray

**A page that starts downloads by itself can no longer flood you**
- Adverts and tampered-with pages can begin a download every second or two, and each one used to open its own window — dozens of them, one after another, for as long as the page kept going. Past six in fifteen seconds DDM stops taking them, says so once in the tray, and leaves that kind alone for a minute
- Nothing is downloaded and nothing is lost: those downloads are simply not asked about. Only what a browser sends on its own is ever held back — a link you paste, drop or add yourself always goes through

**Age-restricted videos, with your own account**
- YouTube treats a request carrying only cookies as signed out, so a video you are old enough to watch was still refused. DDM now presents your session the way your browser does, by signing the moment, your session and the address together, so your own signed-in account answers for you
- Sign in to YouTube in your browser, make sure that account's age is confirmed there, and start the download with DDM's browser button. DDM can't confirm your age for you, and doesn't try to: it only stops getting in the way of an account that already has
- The message you get when you aren't signed in now says exactly what to do

**Joining video and sound is faster**
- The joined file is now built next to the file it is about to become, so finishing it is a rename instead of a second copy of every byte. DDM's parts folder is often on a different drive from your downloads, and a joined video can be several gigabytes — that copy was pure waste
- Nothing about the joining itself changed: it still never re-encodes, so the picture and sound are untouched

**Google Drive**
- The window that shows a Drive file's size uses up the address it was given — Drive hands out one that answers a single request. The download that followed arrived holding that spent address and was sent Drive's page instead of the file, which is why it still failed every so often. The size window now gives its address up afterwards, so the download looks for its own
- And if a Drive download is handed a page anyway, DDM no longer stops and tells you so. Nothing had reached the disk, so it quietly asks Drive for a fresh address and starts again. Only a second refusal is treated as a real one

## 4.4.2 — December 2026
**Google Drive, properly this time**
- Google's confirmation page hands out a token that works for exactly one request. DDM was resolving the link twice — once for the window that shows the file's size, once for the download — and checking each result with a HEAD before using it. Three requests where one would do, and the HEAD spent the token the download was about to need. So the size came back right (3.70 GB) and the download then failed saying it couldn't get past the page
- The address is now found once and shared: the size window and the download that follows use the same one, kept for four minutes
- The address is no longer checked with a HEAD first. Google answers a HEAD on it with the page again, so the check was both wrong and expensive. If the address does turn out to be a page, the download sees that in the first bytes and stops before anything reaches the disk
- A page DDM can't read the form on no longer fails outright: it falls back to the plain address, which is safe now that the first bytes are checked
- When Drive does answer with a page, the address is thrown away, so Resume looks for a fresh one instead of retrying a spent token

## 4.4.1 — December 2026
**Google Drive: the 2 KB "download" that was really Google's web page**
- A big Drive file never comes back from `&confirm=t`: Google always puts its "we can't scan this for viruses" page in the way, and the address behind that page carries a `uuid` only that page knows. When DDM couldn't read the form on that page it handed back the `&confirm=t` address anyway — the one it had just proven answers with HTML — so a 3 GB file arrived as a 2 KB page saved under the file's name. It now says what went wrong instead, and tells you to start the download in your browser so DDM can take it over
- The address DDM builds from the form is checked before it is used: if Google answers that one with a page too, the download fails with a reason rather than saving it
- Download File Info asked the Drive page for the file's size, so it showed 2 KB, "Resume: no" and a guessed file type before you had even started. It now gets past the page first, so the size, name and ending you see are the file's own — and when Drive refuses outright, the window says so
- What Drive answered at each step is written to the log (Options → Data → Logs), so a link that still fails can be diagnosed

## 4.4.0 — December 2026
**Twenty-one languages, a flag beside each one**
- Chinese (Simplified) and Chinese (Traditional), written the way each is really used: 檔案 / 軟體 / 影片 / 網路 in the Traditional one, and Microsoft YaHei UI and JhengHei UI so the text isn't drawn in a fallback face. `Same as Windows` sends zh-TW, zh-HK and zh-MO to Traditional and zh-CN to Simplified
- Ten more languages: German, Russian, Japanese, Korean, Italian, Turkish, Vietnamese, Thai, Polish and Dutch — 1,662 texts each, every window, menu, button, message and notification
- Every language is now complete. The eight that were already there had gaps; all of them are filled, and all twenty are checked for missing `{1}` pieces and missing line breaks: none left
- A small flag beside each language in Options → General, drawn by DDM itself so the repository carries no third-party artwork
- A defect that was already shipping: the merge tool stripped leading and trailing spaces, so " · {1} left" lost its separator in every language. Fixed, and every language rebuilt

**Starts faster and holds less**
- The language tables are read in two stages. The twenty of them are over a megabyte of text and DDM shows one at a time, so only each one's name is read at startup and a table is parsed when somebody actually reads in that language. Adding ten languages costs nothing at startup

**Google Drive, and any site that sends a page instead of a file**
- A download that comes back as a web page is no longer saved under your file's name. That was the "it says finished but it won't open": Drive answers with an ordinary 200 and an HTML page when it won't hand the file over, and nothing noticed
- Drive's refusal is now read and told to you in plain words: its daily limit for that file, not shared with everyone, signed-out, or deleted
- Large files: the confirm form is answered with every hidden field it carries, not just a guess at one
- A file is not called finished when what is on the disk is shorter than the size the server gave. A quiet write failure or a part that never arrived is now an error, not a "finished" download

**YouTube**
- The player request now carries your own session, which is what the "sign in to confirm you're not a bot" check was asking for on shared and VPN addresses, and transient failures are retried three times. Nothing here works around Google's checks; when one is shown, the message names the likely cause and what to try

**Security**
- A format-string flaw in DASH streaming: a segment template's "%05d" comes out of the site's own manifest and was handed to printf, so a hostile manifest could have written into DDM's memory with "$Number%n$". The width is now read by hand and nothing else is honoured
- Zip bomb: an archive entry may no longer unpack to more than the archive says it holds
- curl 8.11.1 → 8.23.0, mbedTLS 3.6.2 → 3.6.8, OpenSSL 3.5.0 → 3.5.10, libtorrent 2.0.10 → 2.0.16, miniz 3.0.2 → 3.1.1
- Audited and found sound: filename sanitising, archive path traversal, the update mechanism's signature and pinning, the phone remote's key comparison and lockout, cookie scoping

**Updates**
- DDM looks for a new version at every Windows start and again when a download finishes
- A version is announced at most three times, and never twice in one day

**Smaller things**
- Open folder no longer opens DDM's own parts folder while a download runs: it shows the folder the file will be saved in
- Open on an unfinished download says it hasn't finished, instead of claiming the file was moved or deleted
- The download dialog shows the page a file came from, not the file's own host

## 4.3.3 — November 2026
**The speed reads smoothly, like IDM's**
- The speed no longer stalls and then leaps. It is now worked out from the bytes of the last second and a half rather than from one half-second bucket, so bursty arrivals from many connections no longer swing the figure
- It is drawn 15 times a second instead of twice, gliding from one figure to the next: the number moves instead of stepping. Measured on a steady download, the jump between one drawn figure and the next fell from 3.0% to 0.36%, the worst from 22% to 5.3%, and figures that leapt visibly from 5 to none
- Smoother does not mean slower: a real drop in speed is now reflected in 2.3 s instead of 3.6 s, and the time left steadies with it
- The same everywhere it appears: the download window, the list's Transfer rate column, the status bar and the tray panel

## 4.3.2 — November 2026
**An engine that follows the browser (browser add-on 4.0.8)**
- "Access denied" on sites that give a video only to a real browser (videezy.com and others): the add-on notes exactly how the browser's own player asked for each file and stream (its User-Agent, Referer, Origin, Accept and the site's own extra headers; never cookies), and DDM asks the same way. This needs no rule per site, so it keeps working when a site changes what it checks
- TikTok and other reels (Instagram, Facebook, X): after swiping to the next video, DDM no longer offers the one before. When the page's video isn't as long as the one playing in the browser, DDM takes what the browser is playing; on feeds, the file loaded last is used, not the biggest
- File names: the video's own name instead of the page's slogan ("Woman Swiping On A Smartphone - Free HD Video Clips & Stock Footage at SiteName" is saved as "Woman Swiping On A Smartphone"), and no more files called "Video Player"
- "Download this video" keeps its place while you move the pointer to it: it no longer jumps to another video, a preview or the next reel under the pointer, or when another video starts playing meanwhile

## 4.3.1 — November 2026
**The right video, under its own name (browser add-on 4.0.7)**
- Dailymotion: opening another video no longer offers the first one again. Its player keeps one address for every video, and DDM remembered the answer by that address; DDM now takes the video from the tab's address (or, inside other sites, from the stream the player loaded last)
- Files are no longer all called "Dailymotion Video Player.mp4": a player that sits in a small page of its own ("Player", "Embed") gets the name of the page you are looking at
- The site's name is left off the end of the file name ("Holiday in Rome - SiteName" → "Holiday in Rome") on sites DDM has no rule for
- A page that loaded several streams (an advert, then the video): DDM takes the one as long as the video playing in the browser, otherwise the longest
- Players that play video after video on one page: each video is read afresh (the answer is no longer reused for half an hour)
- Upright videos are named by their short side: 1080 × 1920 is 1080p, not "1920p 2K"

**Streams start sooner**
- HLS: the picture's list and the sound's list are read at the same time, and lists DDM read a moment ago for the quality list aren't asked for again
- A server that only answers DDM's second kind of request is asked that way at once from then on

## 4.3.0 — November 2026
**Free and open source**
- DDM is now free for everyone, with every feature and no time limit: the 30-day trial and licence keys are gone. A DDM that was locked after its trial works again once it's updated
- DDM is open source under the GNU GPL, version 3: the whole program, its browser add-ons and its setup are in this repository, with how to build them (BUILDING.md)
- DDM.exe needs nothing installed beside it: no runtime, no framework, no extra library, on Windows 7, 8, 10 and 11 alike
- Help → About DDM links to the source code and the licence; Help → Register and Buy are gone

**Videos from more sites (browser add-on 4.0.6)**
- Dailymotion works again: DDM lists every quality, on dailymotion.com, dai.ly links and Dailymotion's player inside other sites; it says so when a video isn't shown in your country
- "Download this video" no longer ends at "Open in DDM" on sites DDM has no rule for: the add-on notes what the page's own player loads for as long as the page is open (before, it forgot after 90 seconds, and whenever the browser put the add-on to sleep)
- Streams are recognised by what their server says they are, also when their address has no .m3u8, .mpd or .mp4 in it
- Sites that answer a stream's list of qualities only to a real browser: the add-on reads the list itself and hands it to DDM
- Players that load picture and sound as two separate files: DDM joins them into one MP4
- When a page loaded several streams, the one with the most qualities is listed

**Subtitles: every language, your choice**
- Download Video lists every subtitle language a video offers; tick the ones to save (all, some or none). Your usual languages are ticked to begin with
- Subtitles are now found beyond YouTube: Vimeo, Dailymotion, streams with subtitle tracks (HLS, DASH) and pages whose player lists them; each is saved as name.<language>.srt

**The quality list, faster**
- The browser button reads a video's qualities ahead of your click and looks again by itself when the player hadn't loaded its stream yet, so the list is there the moment you click
- An empty answer is no longer remembered for ten minutes (the reason the button kept offering only "Open in DDM")

**Download complete: drag the file out**
- A hand at the top right of Download complete: press it and drag the file into a folder, onto the desktop or into any program, like in IDM. The file's name and path can be dragged too

**Updates**
- A new version pops up by itself when DDM starts, and when you bring DDM back from the tray after a few hours; while DDM keeps running it asks at most once a day
- After an update DDM says what's new once; the installer it used is removed, and an older DDM left in another folder is taken away (your downloads, settings and portable copies are never touched)

**Light and dark**
- Switching between light and dark spreads the new look out in a soft circle from where you clicked, over every DDM window at once (Windows' "Show animations" off: it simply changes)

**One tray icon for all downloads, like IDM**
- Download windows minimized to the tray now share DDM's own icon instead of getting one each
- Click DDM's tray icon: a panel shows every download live, with its bar, percentage, speed and time left; click one to bring its window back
- The icon's tooltip lists the running downloads with their percentages
- Options → General → Download windows in the tray: "Get an icon each" brings the old way back

## 4.2.2 — November 2026
**The download window**
- Its title bar now has two minimize buttons, like IDM: the green arrow (Minimize to system tray) sits next to Minimize, Maximize and Close; the usual – still puts it on the taskbar
- The speedometer and the speed graph are gone; Show details / Hide details now shows or hides the parts of the file
- Everything else stays as it was: the rows, the progress bar, Speed limiter, When done, Security, the tray icon and its menu

## 4.2.1 — November 2026
**The download window, like IDM's**
- Download status now shows one row each: URL, Status, File size, Downloaded with its percentage, Transfer rate, Time left and Resume capability
- A big progress bar with the percentage on it: stripes slide while it downloads, amber when paused, red on an error (with what went wrong written under it)
- Show details / Hide details: the speedometer, the speed graph and the parts of the file are in the details; the window now really gets smaller when they're hidden, and on a small screen it opens with them hidden
- A second minimize button, like IDM: the green arrow at the top right (also in the title bar's menu) hides the window in the tray with its own icon; the title bar's – now puts it on the taskbar (Options → General can make it go to the tray again)

**Unfinished downloads stay out of your folders**
- .ddmpart files and a video's separate picture and sound now wait in DDM's own folder for unfinished downloads; your folders only ever get the finished file
- Options → Downloads → Folder for unfinished downloads lets you choose where they wait; what's already there moves along
- Downloads started with an older DDM finish where they already are

**TikTok**
- Reels that still said "No video was found" are found: the browser add-on (4.0.5) also catches the posts TikTok's own player loads as you scroll
- Photo slideshows offer their song, and DDM says when a post has no video

## 4.2.0 — November 2026
**DDM in your language**
- DDM now speaks বাংলা (Bengali), हिन्दी (Hindi), اردو (Urdu), العربية (Arabic), Español, Français, Português (Brasil) and Bahasa Indonesia, as well as English
- Options → General → Language changes every window, menu, button, message and notification at once; "Same as Windows" follows Windows' own language
- Bengali and Hindi use Windows' own fonts for them; Arabic and Urdu read from right to left
- File names, websites, video titles and your own categories always stay exactly as they are

**Videos**
- TikTok: reels that showed only "Open in DDM" now list every quality — your browser reads the post with your own session and hands it to DDM, so TikTok can't hide it any more
- Bilibili (bilibili.com, b23.tv links, multi-part videos, series episodes, bilibili.tv): every quality up to 4K, picture and sound downloaded with many connections each and joined into one MP4; with your browser's sign-in you get the qualities your account allows

**Security**
- Your browser's cookies for a site are sent only to that site, never to another site a download link redirects to
- A downloads list file someone sends you can no longer place files in Windows' startup folders or other system folders
- "Save page as PDF" locks the page copy down before anything in it can run
- X-Ray can't be made to use too much memory or read past a damaged archive's data
- Windows parts DDM loads by name always come from Windows' own folder
- The phone remote and the local player can't be held up by a slow or broken connection

## 4.1.1 — November 2026
**TikTok**
- Swiping through the feed: the button always downloads the video you're watching, even when the address bar still shows another one
- Every TikTok video is saved under its own caption (never "TikTok Embed.mp4" again), with its creator's name when it has no caption
- The download window shows the video's cover picture, like for YouTube
- When TikTok refuses DDM's first way of reading a video, its player page is read properly: caption, cover, length and the video itself
- Every quality TikTok has for a video is offered (1080p, 720p, 540p…)

**Facebook, Instagram, Threads**
- Reels and videos are saved under the caption the creator wrote, with the video's own cover in the download window

**Windows**
- "File already downloaded" and the browser add-on questions: the window is now as wide as its buttons, so no button is ever cut off
- "Add DDM to your browser": after clicking Add, the longer button no longer covers the browser's name

## 4.1.0 — November 2026
**Videos**
- TikTok: videos from the For You feed and from shared links (also links without the creator's name) are found again; DDM tries the video page and TikTok's own player page, with the cookies TikTok hands out
- When a site refuses to show its qualities, the button's **Best quality** downloads the very file your browser is playing, with your browser's sign-in — no more "No video was found"
- The button's menu says so when a site takes long to read, instead of waiting without a word
- Every video gets its own name: the caption shown next to it (TikTok feeds), its title, or its number — never "(20+) Facebook" or another tab title again, so downloads no longer ask to replace each other

**Updates**
- DDM's updates and site rules now come from github.com/officialdedsec/ddm (the old address is still read too)

## 4.0.9 — November 2026
**Playlists, channels and subscriptions**
- Download a whole YouTube playlist or channel at once (videos, Shorts or live): paste its address or use Tasks → Download playlist or channel…, untick what you don't want, choose the quality (up to MP3) and the folder
- Long playlists are read completely, not only their first page
- Subscribe to a playlist or channel and its new videos download by themselves, in the quality you chose (Tools → Subscriptions… to check now, pause or unsubscribe)

**Phone remote**
- Tools → Phone remote…: scan the QR code with your phone and see every download with its progress and speed; add links, pause, resume or remove downloads from the phone — nothing to install
- Works only inside your own network and only with the link's secret code; wrong tries are locked out; New link makes a new code at any time

**Play while downloading**
- Right-click a video or song → Play while downloading: DDM's player plays what has arrived, and when you jump ahead, that part of the file is fetched first
- Play in DDM for finished files, and Play in your browser for formats Windows can't play

## 4.0.8 — November 2026
**Videos**
- More sites by DDM's own engine: Snapchat, and every site that describes its videos in the page's data (JSON-LD, Next.js and app data), with all their qualities
- **Adapts by itself when sites change**: DDM's site rules (signed by DedSec) update by themselves every few hours, and at once when a video can't be found — no new version needed
- No outside programs at all any more: the spare torrent program (aria2) and the full FFmpeg download are gone; torrents use DDM's built-in engine only, and File tools use DDM's own built-in tools

**DDM updates itself**
- New versions are downloaded, checked (signed by DedSec) and installed by themselves as soon as nothing is downloading; DDM comes back the way it was, in the tray if it was there (Options → General → Update DDM by itself)

**Your own categories**
- View → Add category… (or right-click the categories): your own categories with their own file types and folder; rename, delete, change file types or folder with a right-click

**Fixes**
- The Undo card after removing downloads stays inside DDM's window: minimizing or closing the window to the tray ends it (the removal is final)

## 4.0.7 — November 2026
**Videos from every site, with DDM's own engine**
- DDM now reads videos from **any site** by itself — YouTube, Facebook, Instagram, Threads, TikTok, X, Vimeo, Dailymotion, Reddit and every other site with a video player (also players embedded from another site, and YouTube videos shown in other pages). Nothing is downloaded or installed for videos any more, ever
- **Every quality** of streamed videos (HLS .m3u8 and DASH .mpd): pieces are fetched many at a time on kept-open connections, key-protected streams (AES-128) are decrypted, separate sound tracks are joined, and one normal MP4 comes out without re-encoding. Live streams are recorded until you stop them
- The quality list appears in milliseconds once the page has arrived (even very large pages)
- **Resume that doesn't give up**: stream pieces are kept one by one, and when a site's video address expires DDM reads the page again by itself and carries on from the same byte or piece
- The old video component and its helper programs are gone; DDM removes what earlier versions fetched

**Download windows**
- Minimize a download window and it gets **its own tray icon**, like IDM: it fills up as the file arrives (green / amber when paused / red on an error) and its tip shows the name, percentage, KB/s and time left. Double-click it to bring the window back; right-click it to Show, Pause / Resume, Stop or Cancel
- Speeds in **KB/s** like IDM (for example 1,536 KB/s) in the download window, its Peak and per-connection speed, the list's Transfer rate, the status bar and the tray, with MB/s and Mbit/s underneath the big number
- **X-Ray opens instantly** from Download File Info: DDM reads the archive's contents as soon as the window shows it (the start and end of the file at the same time), and X-Ray says how long it took in milliseconds

**Tools**
- **Remove image background** (File tools → Pictures, or right-click a finished picture → File tools): the subject cut out on a transparent PNG by a small neural network built into DDM, with edges refined against the picture — on your PC, nothing uploaded, in a few seconds
- File tools make H.264 videos, AAC sound and GIFs with DDM's own built-in tools (Windows' own H.264 encoder): no extra download

**Security and fixes**
- Addresses from web pages, playlists and redirects can only be web or FTP addresses (never files on your PC)
- A page's cookies are sent only to that page's own site, never to other sites its videos come from
- Thumbnail and subtitle names are cleaned before they're saved
- A dead video address is no longer retried several times a second; the waits grow
- Very large or unusual web pages can't slow DDM down or make it stop

## 4.0.6 — November 2026
**YouTube without waiting**
- DDM reads YouTube videos itself: no helper to download, nothing to install (no Python or other programs), so even the first YouTube video starts at once
- Joining video and sound, and making MP3s, is built into DDM (installed with it): no more "Preparing video merging…" on the first video
- YouTube streams download with all of DDM's connections from the first second, in pieces YouTube doesn't slow down
- An expired YouTube address is renewed by itself and the download carries on from the same byte
- Thumbnails and subtitles (.srt) for YouTube are saved by DDM itself
- Copying, cutting, MP3 conversion and metadata removal in File tools no longer need a download either
- For other sites, and for YouTube videos that need sign-in or are age-restricted, DDM's video component is fetched quietly in the background a few minutes after DDM starts, so it's ready before you need it
- Only one "Download complete" window when a video finishes while its window is still open

## 4.0.5 — November 2026
**Downloads and the list**
- One Pause / Resume button that follows what's selected, a new **Stop** button (a stopped download waits until you start it yourself), and one Pause all / Resume all button — all three now act on exactly what they say
- Removing downloads (one, several, or Delete finished) shows an **Undo** card for 3 seconds (`Ctrl+Z` works too)
- Right-click a finished file → **Move / rename…**
- View → **Hide categories** / Show categories (`Ctrl+B`): the panel slides away and back
- File Properties shows exactly how long a file took (to the second, pauses not counted)
- No more "All downloads are finished" pop-up
- Download File Info shows the file's own Windows icon (PDF, Word, programs…) and keeps downloading at full speed from the moment it opens

**Torrents**
- Right-click: Start / Pause, Stop, Force start, **Copy magnet link**, and Delete torrent (keep files, delete the .torrent file, delete torrent + data, or delete only the data)
- Share (seed) switches to Stop sharing at once

**Options and browsers**
- Options → Connection → **User agent** for links you add yourself: ready-made choices or your own (checked before it's saved)
- Options pages scroll smoothly
- Add DDM to your browser finds every browser on the PC (also Opera GX, Yandex, Chromium, Waterfox, LibreWolf, Floorp) and opens the store page in that browser, not the default one

**Licence and security**
- The 30-day trial can't be restarted by deleting files or registry keys, and setting the clock back or forward doesn't change it; after 30 days DDM opens only the activation window
- Contact: admin@dedseec.com (in About, Register DDM and the installer); setups are also signed with the renewed certificate
- DDM's helpers run in their own clean environment: programs installed on the PC (such as Python) can't change how they work
- Help search and index boxes show the text cursor again

## 4.0.4 — November 2026
**New download window**
- A redesigned download window with a live speedometer: the transfer rate in MB/s (or KB/s) and Mbit/s, with a scale that grows with your speed
- Progress, downloaded / total, time left, peak speed and resume support at a glance, plus a graph of the speed over the last seconds
- The parts of the file shown as blocks that fill in as they arrive, with the number of connections and the speed of each
- Speed limiter: pick a speed with one click (64 KB/s to 10 MB/s) and see how fast it goes right now
- When done and Security tabs laid out as cards; warnings stand out in colour
- Follows DDM's light and dark look, also while the window is open; same size as before, and every button and option is still there

## 4.0.3 — November 2026
**Dust effect**
- Removed downloads turn into fine dust that blows away, and the rows below slide up into the gap
- Download File Info and download windows turn to dust when you close or minimize them (they close at once; nothing waits)
- On/off in Options → General; skipped when Windows' "Show animations" is off and in Remote Desktop
- Download File Info can now be minimized to the taskbar

**Security**
- Save page as PDF: the page copy is locked down, so it can't run code or read files on your PC into the PDF
- DDM only opens web (http / https) addresses from download pages, never local files or other protocol handlers
- Very long file names are shortened without breaking letters of other languages

## 4.0.2 — November 2026
**New torrent engine**
- A faster BitTorrent engine built into DDM (nothing extra to download), with progress kept through restarts
- Torrent details window: General (progress, ratio, seeds and peers, availability, pieces), Files (choose files and High / Normal / Low priority), Trackers (add, remove, update now), Peers, and each torrent's own options
- Sharing (seeding) that stops by itself at a ratio or after a time, per torrent or for all; what was sharing shares again when DDM starts
- Options → Torrents: port with automatic router setup (UPnP / NAT-PMP), DHT, peer exchange, local peers, µTP, encryption, anonymous mode, IP blocklist, connection limits, first and last pieces first, move finished torrents, watch folder, trackers added to every torrent
- Tools → Create torrent: make a .torrent (v1, hybrid or v2) from a file or folder, get its magnet link, and share it at once

## 4.0.1 — October 2026
**Fixes and improvements**
- Download all links / all images / selected links: one window lists everything found on the page (never a window per link). Tick what you want, show one kind at a time (videos, pictures, music, archives, documents, programs, torrents, web pages), and save into category folders or one folder of your choice
- Links without a file name get a proper name and extension from the server before they start
- Save this page as PDF is much more reliable: it saves the page as you see it, tries a second way and the other browser before giving up, and isn't blocked by folder protection or antivirus
- Facebook and Instagram Reels and TikTok videos are named after their real caption (no links, hashtags, mentions or "| Facebook" endings)

## 4.0.0 — October 2026
A new DDM, rebuilt from the ground up as a small native Windows program.

**Security**
- Link & site check: look-alike, brand-new and malware sites, disguised programs, bait names — Safe / Be careful / Dangerous in Download File Info
- Security tab in every download window: live SHA-256, the server's checksum, antivirus result, Mark of the Web
- Programs disguised as other files are flagged when they arrive
- X-Ray: look inside ZIP, RAR, 7z, ISO, TAR, CAB, torrents and programs before downloading
- Metadata remover for photos, videos, music and Office documents

**Speed and reliability**
- Up to 32 connections, several network connections at once, every part checked
- Downloads start while the download window is open
- Automatic resume after connection drops; Refresh download link for expired links
- Speed limit lifted while nothing else uses the internet

**Videos**
- "Download this video" button above videos, with every quality; opens at once
- HLS streams, thumbnails and subtitles; sizes shown as exact, estimated or unknown

**Browser add-ons** for Chrome, Edge, Firefox, Opera, Brave and Vivaldi: Save page as PDF, download all links / images, a one-time welcome page

**Program**
- Minimize download windows to the tray; hideable tabs
- File tools from the right-click menu; statistics count finished downloads only
- Quiet automatic updates from GitHub, verified by signature and SHA-256
- Uninstaller that asks before removing your files or DDM's data
- Your DDM 3.x download list comes along on first start
