# miniz 3.1.2

The desktop importer reads locally selected ZIPs using the amalgamated sources from [miniz 3.1.2](https://github.com/richgel999/miniz/releases/tag/3.1.2). The release archive SHA-256 is f0446d863f9c19926ad9483c523fdc42e42b8d4a6a431d27e09d49c79a140d9a.

Only miniz.c, miniz.h and [LICENSE](LICENSE) come from the release. Line endings are normalized and whitespace on two blank lines in the header is removed. The build disables stdio, timestamps, compression, ZIP writing and the zlib compatibility API. The archive reader works on a bounded memory buffer. The portable app includes the license in NOTICE-BetterPhoenix.txt.
