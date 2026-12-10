; What the Windows installer's "Install OpenRGB" step downloads, each pinned
; by SHA-256: a file that differs in any way is refused. Moving to a newer
; version is a deliberate change here: download both files, check them, and
; put the new names and hashes below.

; OpenRGB's own installer (codeberg.org, linked from openrgb.org/releases.html).
; Not signed, so this hash is the only check. Installed without its service,
; which OpenRGB calls experimental.
#define OpenRgbVersion "1.1"
#define OpenRgbUrl "https://codeberg.org/OpenRGB/OpenRGB/releases/download/release_1.1/OpenRGB_1.1_Windows_64_8e16de2.msi"
#define OpenRgbSha256 "a4ce48a5e1532750ad4f5248424d42f7f2c710775cee88db070ccdb63c549caa"

; PawnIO (pawnio.eu), the driver OpenRGB uses for RAM and some mainboards.
; GitHub publishes this hash with the release.
#define PawnIoVersion "2.2.0"
#define PawnIoUrl "https://github.com/namazso/PawnIO.Setup/releases/download/2.2.0/PawnIO_setup.exe"
#define PawnIoSha256 "1f519a22e47187f70a1379a48ca604981c4fcf694f4e65b734aaa74a9fba3032"
