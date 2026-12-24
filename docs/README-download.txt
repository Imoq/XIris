XIris - a modern graphics engine for Final Fantasy XI

INSTALL

XIris replaces dgVoodoo and other Direct3D 8 renderers. Back up and remove
any you have first.

1. Close FFXI.
2. Copy d3d8.dll and the xiris folder into the folder containing pol.exe or
   your usual game loader (such as xiloader.exe).
3. Copy the settings addon for your launcher:
     Ashita:    copy addons\xiris into Ashita's addons folder
     Windower:  copy windower\xiris into Windower's addons folder
4. Launch the game as usual and log in.
5. Load the addon and open the settings panel:
     Ashita:    /addon load xiris   then  /xiris
     Windower:  //lua load xiris    then  //xiris

XIris runs without the addon too, but you need it to open the settings panel.

UPDATE

Close the game and copy the new files over the old ones. Your settings are
kept.

"THE GAME IS LIMITED TO 2 GB", OR ZONES STAY BLACK

The program that starts your game needs 4 GB support. This mostly affects
Windower, which starts Square Enix's pol.exe.

1. Close the game and back up pol.exe.
2. Set its large-address-aware flag with a 4 GB patch tool, or with Visual
   Studio's  editbin /LARGEADDRESSAWARE pol.exe
3. Do it again if the warning returns after a PlayOnline update.

MORE HELP

  Guides:           https://github.com/KraturLabs/XIris#documentation
  Troubleshooting:  https://github.com/KraturLabs/XIris/blob/main/docs/TROUBLESHOOTING.md
  Discord:          https://discord.gg/BWa8JWFbDD

XIris is free software under the GNU General Public License, version 3 or
later. See the licenses folder. XIris contains no game files and is not
affiliated with Square Enix, NVIDIA or AMD. Check your server's rules before
using it.
