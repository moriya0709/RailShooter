# city テクスチャの変換

Visual Studio の x64 Native Tools Command Prompt から、リポジトリのルートで実行する。

```bat
cl /nologo /std:c++20 /EHsc /O2 /I project\externals\DirectXTex tools\convert_city_textures.cpp /Fe:tools\convert_city_textures.exe /Fo:tools\convert_city_textures.obj /link externals\DirectXTex\Bin\Desktop_2022_Win10\x64\Development\DirectXTex.lib windowscodecs.lib ole32.lib d3d12.lib dxgi.lib
tools\convert_city_textures.exe project\Resource\city\Texture project\Resource\city\TextureDDS
```

DirectXTex の Development x64 ライブラリを先にビルドする。JPEG を最大 512px に縮小し、ミップ付き BC1 sRGB DDS を生成する。元ファイルは変更しない。city の glTF は DDS がある場合にそれを優先する。変換元を更新した場合は再実行する。

アトラスを再生成する場合は、削除済みの元の glTF、bin、JPEG を Git 履歴などから復元したうえで、Pillow と NumPy を使える Python で `python tools/atlas_city.py` を実行し、続けて `tools\convert_city_textures.exe project\Resource\city\Atlas project\Resource\city\Atlas 4096` を実行する。生成した JPEG は DDS 変換用の中間ファイルで、変換後は不要。アトラスは 8px の余白を保つためミップを4段に制限する。UV が範囲外の3面は個別の DDS を使う。
