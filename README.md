<p align="center">
  <img src=".github/AppIcon.png" alt="" width="160" height="160">
  <h1 align="center">Icon Composer</h1>
  <p align="center">Apple's editor of layered Liquid Glass icons, for Windows, in C++ over <a href="https://github.com/JeanxPereira/Glassier">Glassier</a>.</p>
</p>

It opens, edits and saves `.icon` documents as Apple's Icon Composer does: layers and groups, the glass of each group, the
variants of each appearance and platform, and the icon drawn as macOS and iOS 26 and 27 draw it. It is an independent project
and is not affiliated with Apple.

## What it does

- Layers from SVG and raster pictures, in groups, moved on the canvas with guides that snap.
- Fills, blend modes, shadow, blur, translucency, refraction and the light on the edges, for all looks or for one.
- The looks side by side: default, dark, clear and tinted, for iOS, macOS and watchOS.
- Export to PNG, by platform, look and size.

The blur of the material behind a group is kept in the document and not drawn yet.

## Installing

Download the zip of the [latest release](https://github.com/JeanxPereira/Icon-Composer/releases/latest), extract all of it and open
`IconComposer.exe`. The first time it asks to download the fonts and symbols it draws with, from Apple's own server. It is made and
tested on 64-bit Windows 11, with a graphics card that has Vulkan.

## Building

It takes CMake 3.28, Ninja, Clang and the Vulkan SDK, and Glassier's source tree beside this one (or at `GLASSIER_DIR`), with the
assets Glassier's own README tells how to bring.

```
cmake --preset windows
cmake --build --preset windows-release
ctest --preset windows-release
```

The program is left in `%LOCALAPPDATA%\Glassier\Apps`.

## Layout

- `Source/Document/` the `.icon` document: its words, its values for each look, its history.
- `Source/Drawing/` the document as Glassier's icon painter takes it.
- `Source/Editor/` the window.
- `Source/Check.cpp` pictures of icons and of the window, and times, for checking.

## License

[Mozilla Public License 2.0](LICENSE). Apple's fonts, symbols and pictures, the program's icon among them, are Apple's and are not in this repository's license.
