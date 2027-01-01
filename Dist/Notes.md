Icon Composer was written again from the start, over [Glassier](https://github.com/JeanxPereira/Glassier), as close to Apple's own as it could be read.

- The whole window: layers and groups, the canvas with guides that snap, the inspector with a value for each look and platform, undo, menus and keys.
- The icon is drawn on the graphics card as iOS and macOS 26 and 27 draw it, in every look: default, dark, clear and tinted.
- A strip of previews at the sizes of each platform, and export to PNG by platform, look and size.
- The command-line program of 0.1.0 is gone.

Not yet: the blur of the material behind a group is kept in the document and not drawn. A few symbols of the inspector are macOS's nearest, and Apple's own pictures for the background are not there: they belong to Apple's program, which is not downloaded.

1. Download `@NAME@.zip` and extract all of it to a folder of its own.
2. Open `IconComposer.exe`. The first time, Windows may say that it does not know the program, because it is not signed: **More info**, then **Run anyway**.
3. It asks to download the fonts and symbols it draws with (40 MB), from Apple's own server. This happens once.

It is made and tested on 64-bit Windows 11, with a graphics card that has Vulkan. It is an independent project, not affiliated with Apple.

<sub>SHA-256: `@SHA256@`</sub>
