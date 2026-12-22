KH2 Cutscene Editor
===================
Move the characters in Kingdom Hearts II Final Mix's story cutscenes, for the KH2 Coop mod. You see the cutscene in a
window and pull the characters where you want them; the game doesn't need to run.

What you need
-------------
1. Kingdom Hearts HD 1.5+2.5 ReMIX on PC, and OpenKH's Mods Manager (https://openkh.dev/), a recent release.
2. KH2's files extracted: in the Mods Manager, Settings > Run wizard, tick KH2 on the page about the game's data. OpenKH says
   it takes 43 GB. If you already build mods for KH2, you probably have them.
3. The KH2 Coop mod, installed and built. Without it you can look around, but nothing shows your changes in the game.
4. Microsoft's .NET 8 Desktop Runtime. If it's missing, Windows says so when you open the editor and gives you the link.

First start
-----------
Unpack the whole zip into a folder of its own, one you can write to (not Program Files), and open "Cutscene editor.exe".
Windows may warn about an unknown publisher, because the program isn't signed: More info > Run anyway.
A window then shows what was found and what is missing, and how to get it. Press Start when it lets you.

How to use it
-------------
- Pick a cutscene in the list. The search box finds it by name; "By world" sorts the list.
- Play / pause plays it; the button beside it makes that 2 or 4 times as fast. The slider goes anywhere.
- Pull a character along the ground with the left mouse button, turn the selected one with the right button. Or type the numbers.
- "Only this shot" keeps a change to the camera shot you're looking at.
- Hide, Mirrored: takes a character out, or swaps its left and right.
- "Animation..." gives Roxas another of Sora's animations. Right-click one to give it a name of your own.
- "Suggested spots..." and "Pick close-ups..." show many cutscenes as pictures: click the one you like, and it's saved.
- "Show without changes" shows how it was. Undo goes back one step.
- Save. Then start the cutscene in the game: it reads the file again each time, no restart needed.

Keys: Space play, comma and full stop one frame, Page Up / Page Down the shot before / after, B without changes, Ctrl+Z undo,
Ctrl+S save, F6 next cutscene.

Playing together
----------------
- The game shows the changes only while the other player is connected.
- Both of you need the same cutscene_moves.txt. The editor's own is beside "Cutscene editor.exe"; saving puts it into the mod too.
- To send your work, send that file. To use someone else's, put theirs into the mod's folder (openkh\mods\kh2\...\) and open the
  editor: it asks which one to go on with, and keeps the other. It takes the whole file, so don't both edit at the same time.

What it writes
--------------
Only text files and pictures in its own folder, and cutscene_moves.txt in the mod. It never changes the game's files.
To choose another OpenKH folder, delete settings.txt. To remove the editor, delete its folder.

Known
-----
- In some cutscenes a character jumps back to where a walk began when the next animation starts. That is only in the editor.
- If the editor stops with an error, it writes error.txt beside itself. Please send it along.

Credits and licence
-------------------
Drawn with OpenKH (https://openkh.dev/, Apache License 2.0), which is loaded from your own copy. This editor is part of KH2 Coop,
GNU GPL version 3 (LICENSE.txt): https://github.com/TCM-Murray/Kingdom-Hearts-II-Coop-Multiplayer
Kingdom Hearts belongs to Disney and Square Enix. Nothing of the game is in this download.
