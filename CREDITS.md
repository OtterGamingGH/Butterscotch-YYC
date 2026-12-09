# Credits

**Sonic Triple Trouble 16-Bit** was created by Noah N. Copeland and the Sonic Triple Trouble 16-Bit team. The project uses their game data and art from the user's local copy. Sonic the Hedgehog belongs to SEGA.

## Runtime and Vita tooling

| Authors and maintainers | Project | Contribution |
| --- | --- | --- |
| ButterscotchRunner maintainers and contributors | [ButterscotchRunner/Butterscotch](https://github.com/ButterscotchRunner/Butterscotch) and its [contributors](https://github.com/ButterscotchRunner/Butterscotch/graphs/contributors) | GameMaker data parser, instance types, and event tables. The vendored source snapshot is identified in the [native runtime notes](native-yyc/README.md) |
| xerpi and contributors | [xerpi/libvita2d](https://github.com/xerpi/libvita2d) | Vita rendering library used by the GXM preview |
| VitaSDK contributors | [VitaSDK](https://github.com/vitasdk) | Toolchain, platform headers and stubs, Vita executable and VPK tooling |
| Yann Collet and contributors | [lz4/lz4](https://github.com/lz4/lz4) | LZ4 decoder for the external texture pages |
| Sean Barrett and stb contributors | [nothings/stb](https://github.com/nothings/stb) | `stb_ds` data structures in the vendored Butterscotch subset |
| libsndfile, Xiph.Org, and FLAC contributors | [libsndfile/libsndfile](https://github.com/libsndfile/libsndfile), [xiph/ogg](https://github.com/xiph/ogg), [xiph/vorbis](https://github.com/xiph/vorbis), [xiph/flac](https://github.com/xiph/flac) | Runtime audio dependencies |
| Wolff and DeltaruneVita contributors | [WolffsRoom/DeltaruneVita](https://github.com/WolffsRoom/DeltaruneVita) and its [contributors](https://github.com/WolffsRoom/DeltaruneVita/graphs/contributors) | Reference for external data preparation, tile culling, and tileset addressing |
| Vita3K contributors | [Vita3K/Vita3K](https://github.com/Vita3K/Vita3K) | Emulator used to verify the port |

## Host data patcher

| Authors and maintainers | Project | Contribution |
| --- | --- | --- |
| OtterGamingGH and earlier Vita port contributors | [Sonic Triple Trouble 16-Bit Vita Port](https://github.com/OtterGamingGH/Sonic-Triple-Trouble-16-Bit-Vita-Port) | Original asset conversion and texture-decoder source adapted by this patcher |
| UnderminersTeam and DogScepter contributors | [UnderminersTeam/UndertaleModTool](https://github.com/UnderminersTeam/UndertaleModTool/blob/d73b2cbe89675cc197033f5572c5eb635e67089a/UndertaleModLib/Util/QoiConverter.cs) | GameMaker QOI format reference used by the port's texture decoder |
| Alex Clark and Pillow contributors | [python-pillow/Pillow](https://github.com/python-pillow/Pillow) | Host image decoding and conversion |
| Rudolf Kolbe and Intel ISPC Texture Compressor contributors | [K0lb3/ispc_texcomp_py](https://github.com/K0lb3/ispc_texcomp_py), [GameTechDev/ISPCTextureCompressor](https://github.com/GameTechDev/ISPCTextureCompressor) | Python bindings and BC3 texture encoding |
| Python LZ4 maintainers and contributors | [python-lz4/python-lz4](https://github.com/python-lz4/python-lz4) | Host-side LZ4 compression |
| NumPy, SciPy, and FFmpeg contributors | [numpy/numpy](https://github.com/numpy/numpy), [scipy/scipy](https://github.com/scipy/scipy), [FFmpeg/FFmpeg](https://github.com/FFmpeg/FFmpeg) | Pixel analysis, sample-rate conversion, and Vorbis encoding |

License notices are kept with the [Butterscotch source](native-yyc/butterscotch/LICENSE), [LZ4 source](native-yyc/lz4/LICENSE), and [host patcher](tools/data_patcher/LICENSE). The vendored stb header includes its own license notice.
