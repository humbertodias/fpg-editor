# FPG Editor Qt

Migração progressiva do FPG Editor em Lazarus para C++17 e Qt Widgets.
Desktop e WebAssembly compilam a mesma interface em src/main.cpp e o núcleo
em src/fpg.cpp. A interface Canvas alternativa usa esse núcleo via web/api.cpp.
O processamento dos arquivos é local. Licença GPL v3 em LICENSE.

## Desktop

Com CMake, compilador C++ e Qt Widgets 6.5 ou superior, execute na raiz do projeto

    cmake -S . -B build
    cmake --build build
    ctest --test-dir build --output-on-failure
    ./build/editor

## Qt Widgets no navegador

No Mac já configurado, com CMake e Ninja, execute

    ./scripts/build-qt-web.sh
    python3 -m http.server 8175 --bind 127.0.0.1 --directory build-qt-web

Abra http://127.0.0.1:8175/editor.html. Para repetir o teste no Chrome,
rode em outro terminal na raiz do projeto

    build-tools/env/bin/python tests/browser.py
    build-tools/env/bin/python tests/features.py
    build-tools/env/bin/python tests/menus.py

Os testes usam a janela de 1000 × 760 e o seletor de arquivos HTML do Qt.
O primeiro exporta PNG, importa, salva, reabre, remove e compara os bytes com o original.
O segundo cria um FPG de 32 bits, importa dois PNGs, edita o código e um ponto,
reabre o arquivo e verifica a alternância dos quadros.
Para publicar, use editor.html, editor.js, editor.wasm, qtloader.js, qtlogo.svg e a pasta bennu/ quando disponível.
Sirva .wasm como application/wasm.

### Preparar um novo ambiente macOS

A instalação em build-tools é local e ignorada pelo Git. O Qt 6.12.1 do kit
exige Emscripten 5.0.5. Para instalar em um clone novo, com Python e Git

    mkdir -p build-tools
    cd build-tools
    python3 -m venv env
    env/bin/pip install aqtinstall==3.3.0 playwright
    env/bin/aqt install-qt mac desktop 6.12.1 clang_64 --archives qtbase
    env/bin/aqt install-qt all_os wasm 6.12.1 wasm_singlethread --archives qtbase
    git clone https://github.com/emscripten-core/emsdk.git
    ./emsdk/emsdk install 5.0.5
    ./emsdk/emsdk activate 5.0.5
    cd ..

## Uso e compatibilidade

Abra um arquivo de samples ou um FPG sem compressão. Selecione uma miniatura
para renomear, exportar em PNG ou remover. Importar PNG acrescenta uma imagem
com o primeiro código livre entre 1 e 999. Remover imagem atua imediatamente
em memória, sem desfazer. Salve uma cópia antes de trocar de arquivo ou fechar.
O arquivo pode ficar vazio e receber novas imagens.

| Assinatura | Bits | Conversão na importação |
| --- | --- | --- |
| f01 | 1 | Branco ou transparente pelo limiar de luminância 128, linhas alinhadas a bytes |
| fpg | 8 | Cor RGB mais próxima na paleta existente, índice 0 transparente |
| f16 | 16 | RGB565, zero transparente |
| c16 | 16 | BGR565, magenta transparente |
| f24 | 24 | BGR, preto transparente |
| f32 | 32 | BGRA com canal alfa |

Abaixo de 32 bits, alfa inferior a 128 vira transparência. Nas variantes de
16 e 24 bits, cores opacas iguais à chave transparente recebem um ajuste no verde.
Nomes editados usam até 31 bytes Latin-1. Limites de 64 MiB por FPG, 999 imagens,
8192 por dimensão e 16.777.216 pixels por imagem. As edições preservam os
pontos de controle dos registros existentes e os metadados de código 1001.
Os seis exemplos sintéticos são gerados com python3 tests/fixtures.py.
Falta validar com arquivos reais de diferentes versões do Lazarus.

## Interface alternativa Canvas

Com o Emscripten 7.0.5 ativo

    emcmake cmake -S . -B build-web -DWEB_CANVAS=ON
    cmake --build build-web
    python3 -m http.server 8174 --bind 127.0.0.1 --directory build-web

Acesse http://127.0.0.1:8174 e clique em Ver exemplo.

## Criação, propriedades e animação no Qt

- Escolha a profundidade ao lado de **Novo FPG**. Em 8 bits, a paleta inicial
  tem um índice transparente, um cubo RGB de 216 cores e 39 tons de cinza.
- **Importar PNGs** aceita vários arquivos de uma vez. A ordem segue o seletor
  de arquivos. Cada importação bem-sucedida recebe o menor código livre.
  Se uma imagem falhar, as demais permanecem no arquivo.
- Selecione uma imagem e use **Aplicar código** para gravar um código único de 1 a 999.
- **+ Ponto** acrescenta um ponto no centro. Selecione o índice (a partir de 0)
  e clique na prévia para mover o ponto ativo, ou digite X e Y e pressione
  **Aplicar X/Y**. As coordenadas vão de 0 a 65535. **Excluir** remove o ponto
  selecionado e renumera os posteriores. Os marcadores não são exportados no PNG.
- **Animar** percorre a lista em ciclo a 1–60 quadros por segundo. Selecione
  duas ou mais imagens com Shift ou Ctrl/Cmd para limitar a sequência.
  **Parar** volta à imagem atual. A sequência e a velocidade são apenas de prévia.
- Use **Salvar FPG** antes de abrir outro arquivo. A interface Canvas alternativa
  mantém as funcionalidades da etapa anterior.

## Interface Qt e histórico

Os ícones em icons/ são os bitmaps dos botões do formulário Lazarus
src/editors/fpg/ufpgeditor/ufrmfpgeditor.lfm, incluídos no executável pelo Qt.
A barra Arquivo reúne os comandos de arquivo e edição. A barra ao lado
alterna miniaturas, lista e detalhes e permite importar, exportar, remover e animar.
Clique com o botão direito na lista para acessar o menu de contexto.

**Ordenar** reorganiza os registros do FPG por código, nome de arquivo interno
ou nome da imagem, em ordem crescente ou decrescente. Os empates preservam a
ordem anterior. Para novos PNGs o nome interno usa até oito caracteres e a extensão .png. O resultado afeta a animação e o FPG salvo, sem alterar códigos.

Em FPG de 8 bits, use **Editar → Editar paleta** ou clique na paleta.
Selecione a cor na grade ou pelo índice. Os canais RGB usam valores de 0 a 63,
como no arquivo. Aplique para atualizar todas as imagens que usam os índices
editados. O índice 0 continua transparente. Cancelar descarta as alterações.

**Editar → Desfazer** e **Refazer** recuperam as edições confirmadas, inclusive
ordenação, paleta, código, nome, pontos, remoção e importação em lote.
O histórico é local à sessão do arquivo. Abrir ou criar outro FPG limpa o
histórico. Uma nova edição após desfazer descarta a sequência de refazer.
São mantidos até 50 estados, com descarte dos mais antigos ao registrar uma
edição que ultrapasse 96 MiB de histórico. Alterações de visualização ficam fora
do histórico.

## Languages

English is the default on a fresh installation. Use **Language** to switch
between English, Portuguese, Spanish, Catalan, German, Basque, Italian and Dutch
without closing the document. Desktop uses QSettings. Web builds store the
selection in localStorage for the current origin. Native file pickers use the
language of the operating system or browser.

The UTF-8 tab-separated catalog in languages/ui.tsv is embedded in Qt. Each
entry uses the English label as its key, followed by translations in the column
order of the header. The Canvas build also uses languages/canvas.tsv. Include
ui.tsv and canvas.tsv alongside the Canvas page when deploying it.

With both local servers running, verify switching and persistence with

    build-tools/env/bin/python tests/languages.py

## MAP editor in Qt Widgets

Use **MAP → Open MAP** or **File → Open** to edit an uncompressed .map file.
The pixel editor opens immediately. **Apply** updates the in-memory image.
**Cancel** discards the current drawing session. Back in the main window,
adjust the name, code and control points, or edit the palette of an indexed MAP.
Use **Save** to write a copy as MAP. Save your work before opening another file.

For an image in a graphics archive, double-click the image or choose
**MAP → Edit MAP**. After applying changes, **Save** writes the full FPG.
**MAP → Export MAP** writes only the selected image. The same actions are
available from the image context menu. PNG export remains available.

- Use the pencil or eraser for freehand strokes. Drag to draw a line, triangle,
  rectangle or ellipse. **Filled** applies to closed shapes.
- Choose RGBA channels (0–255). Right-click a pixel to sample its color, or
  select the color picker. Flood fill replaces connected pixels of equal RGBA.
- Zoom ranges from 1× to 32×. The pixel grid appears at 12× and above.
- Undo and redo operate on strokes inside the dialog. Applying a drawing
  session creates one undo step in the main document.
- The editor shows RGBA while drawing. Apply converts changed pixels to the
  original depth. 8-bit MAPs use their existing palette. Unchanged pixels
  retain their original packed bytes, including duplicate palette indices.
- The supported signatures are m01, map, m16, c16, m24 and m32. The standalone
  header uses little-endian 16-bit dimensions and point count, a 32-bit code,
  a 32-byte name and, for indexed images, the palette and 576-byte gamut block.
  The single-image archive used internally reserves code 1001 for metadata.
  The same size restrictions as the FPG editor apply.

The sample MAPs are synthetic. Regenerate them with python3 tests/fixtures.py.
Native tests use Qt Test with the offscreen platform. With the Qt WebAssembly
server running on port 8175, run the Chrome test from the repository root

    build-tools/env/bin/python tests/maps.py

## FNT and FNX bitmap fonts

In Qt Widgets, **Fonts → Open font** or **File → Open** loads an uncompressed
.fnt or .fnx without replacing the active FPG/MAP. Try samples/letters.fnt or
samples/letters32.fnx. **New font** starts with 256 blank slots in FNX 32-bit.
**Generate font** rasterizes printable characters from a Qt font or a local
TTF/OTF. You can choose the size, bold, italic and character set. In the
browser, Qt's built-in fonts and fonts loaded from files are available.

- The grid uses hexadecimal row and column labels. The number field uses a
  decimal byte index from 0 to 255. ISO-8859-1 and CP850 change how the same
  slots map to characters. Empty slots show the character in gray.
- Double-click a slot or choose **Edit pixels**. Set the canvas width and height
  before drawing a new character. Use **Import PNG** to replace a bitmap.
  **Delete** removes the glyph and its metrics. Undo and redo are local to the
  font dialog.
- **Apply** commits dimensions and metrics before switching slots. Resizing
  crops or extends the bitmap on the right and bottom. X and Y offsets move
  the glyph relative to its origin. Advance X controls the next pen position.
  Advance Y contributes to the line height. A space may have an advance without
  pixels. Signed offsets are preserved.
- Type up to 128 characters in **Text preview**. **Text PNG** saves the rendered
  line at its original resolution. **Export PNG** saves the selected glyph.
- Select the target above the grid and use **Export font**. FNX supports
  1, 8, 16, 24 and 32 bits. Classic FNT is indexed 8-bit and only stores
  width, height and vertical offset. Use FNX to keep extended metrics.
  Exporting to a different depth converts a copy. Existing indexed palettes
  and gamut data are retained for indexed output. Other depths use the
  editor's default palette when exporting to 8 bits. Export does not close
  the document or confirm that the browser saved the download.

The editor accepts up to 64 MiB per font, 8192 pixels per dimension and
16,777,216 pixels across all slots. Export rebuilds the absolute offset table
in slot order. Padding and private trailing data are not retained. Font
generation is limited to basic rasterization without outlines or shadows.

Regenerate synthetic fixtures with python3 tests/font_fixtures.py. The native
fonts test checks all 36 source and target combinations. With the WebAssembly
server running on port 8175, run the following browser test

    build-tools/env/bin/python tests/fonts.py

Test generation, export and reopening with the built-in Qt font or set
TEST_TTF to a local path to exercise the TTF/OTF file picker.

    build-tools/env/bin/python tests/generate_font.py
    TEST_TTF=/path/to/font.ttf build-tools/env/bin/python tests/generate_font.py

## BennuGD PRG editor

Choose **PRG → New PRG** or **PRG → Open PRG**, or use **File → Open** with a
.prg or .inc file. The PRG window keeps the FPG/MAP document open in the
background. Try samples/FPGsTester.prg from the original Lazarus project.

- Use the PRG toolbar to open additional tabs, create, save and save as.
  Drag tabs to reorder them. An asterisk marks modified files. Closing a
  modified tab or the editor asks before discarding changes.
- Desktop saves use QSaveFile. On the web **Save** writes project tabs to IndexedDB.
  For standalone tabs it requests a download, and
  Save as prompts for its name. The browser does not confirm completion to
  Qt, so edited tabs keep their asterisk. Verify your downloads before
  closing the tab or reloading the web page.
- Open as defaults to Auto (valid UTF-8, otherwise CP850). Select the input
  encoding before opening legacy files. Encoding controls the active tab's
  output. UTF-8, CP850, ISO-8859-1 and ISO-8859-15 are supported. Saving stops
  if characters cannot be represented. UTF-8 BOMs and uniform LF, CRLF or CR
  endings are preserved. Mixed endings are normalized, preferring CRLF then CR.
  Input is limited to 16 MiB per file. Binary files containing NUL are rejected.
- Syntax highlighting uses the reserved words, locals, constants and function
  names from usynprghl.pas, ubennugdwords.pas and ubennugddocs.inc.
  Use **Complete** for identifier suggestions. Comment toggling applies to
  selected lines. Pressing Enter carries over the indentation.
- Find and replace operate on literal text in the current tab, with optional
  case and whole-word matching. Previous and Next wrap at the ends. Replace
  all is a single undo step. Escape dismisses the search panel.

| Command | Shortcut |
| --- | --- |
| New, open, save, save as | Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+Shift+S |
| Find, replace | Ctrl+F, Ctrl+H |
| Next, previous | F3, Shift+F3 |
| Comment, complete | Ctrl+/, Ctrl+Space |
| Close tab | Ctrl+W |

Qt uses platform shortcuts, including Command on macOS. Browsers can reserve
shortcuts. Use toolbar buttons and tab close controls in those cases.

Native CTest covers highlighting, encoding round trips, indentation, comments,
search and undo. For Chrome with the Qt WebAssembly server on port 8175, run

    build-tools/env/bin/python tests/prg.py
    build-tools/env/bin/python tests/prg_save_as.py

### Compile and run BennuGD64

Open `samples/hello.prg` and press **Run** (F9). The console should show
`Hello from BennuGD!` and exit code 0. **Compile** (Ctrl+F9) builds only.
Run always compiles the current buffer first. **Save DCB** exports the last
successful build. **Stop** interrupts compilation or execution. Double-click
a diagnostic to visit its line in an open tab.

On desktop install matching bgdc and bgdi binaries on PATH or choose their
paths under **Tools**. The editor compiles a temporary copy of the active
tab. Save included files to disk first. The working directory defaults to
the source folder. For a relative include the editor searches ancestors
for the first folder containing it. Unsaved new files use a temporary folder.
Run trusted programs only. Desktop programs have your local permissions.
CTest adds a real integration test when both tools are available at configure time.

For Qt WebAssembly, set `BENNUGD_WEB_DIR` to a BennuGD64 web-wasm32-static
distribution containing bgdc.wasm, bgdi.js, bgdi.wasm, bgdi.data and BUILD_INFO.txt.
The default is `../BennuGD64/dist/web-wasm32-static`. Without bgdc.wasm
the build keeps the source editor and omits the execution controls.
Run `scripts/build-qt-web.sh` with npm installed. It installs the locked
WASI shim and zip.js locally and stages the runtime in `build-qt-web/bennu/`.
Serve that directory alongside editor.html, preserving the directory structure.
Run `build-tools/env/bin/python tests/bennu.py` against port 8175.

### Browser projects

1. Open the PRG editor and click **Project** (Ctrl+Shift+O). Choose **Open folder**
   and select a project folder, for example `samples/pulse`, and confirm the browser picker.
2. Select **Main program**. The default is the root `main.prg`, or the first
   PRG in filename order. Double-click a PRG or INC in the tree to edit it.
3. Press **F9**. The selected program runs even when editing an include.
   Pulse displays a rotating icon and plays a short chord sequence.
   Use **Stop** to return to editing.
4. Use **Project → Projects** to import another copy or reopen a saved project.
   **Close project** returns to compiling the active tab and sibling tabs by
   filename. Switching or closing projects leaves existing tabs open and
   detaches them from the project.

The selected folder is the working directory. Paths are case-sensitive.
The editor preserves nested directories, skips dot-prefixed entries on folder import and
reserves `program.dcb` in the root. Select only files you trust the program
to read. The browser keeps files locally. Each build mounts the folder in
the compiler worker and overlays edits from project tabs. Unrelated tabs are
excluded. Each run creates a fresh in-memory filesystem for the interpreter.
The complete folder must fit in memory. Save DCB exports only bytecode.

The console warns about missing literal includes and common literal media
loads in reachable PRG/INC files. These checks cannot resolve generated names,
macros or conditional branches. The compiler and runtime determine the actual
dependencies. A diagnostic can open the corresponding source in the tree.

### Project library and ZIP backups

Choose **Project → New project** for a starter with `main.prg`, or import
a folder or ZIP containing a PRG. Each import creates an independent local
copy. After reloading, open the PRG editor and select **Project**, then
choose the saved entry by name, main file and timestamp. IndexedDB is local
to the browser profile and site origin, including its port. Clearing site
data removes these copies. Keep ZIP backups of important work.

- **New folder** and **New file** accept paths relative to the project root.
  Selecting a directory supplies its prefix. Supported new files are PRG,
  INC, FPG, MAP, FNT and FNX. New MAPs start at 64 × 64 pixels.
- **Save project** stores the main program selection and all edited project
  source tabs. **Save** from a project source tab does the same. Wait for
  the console confirmation. **Save as** downloads a separate source copy.
- Double-click a resource in the tree. Use **Save** in the FPG editor,
  **Apply** in the MAP editor or **Save to project** in the font editor.
  Font saves retain the original format. **Export font** can convert a copy.
  The next run sees the new resource. The imported disk folder stays unchanged.
- **Export ZIP** includes current project sources, resources and empty
  directories. The archive comment records the main program. Exporting
  leaves unsaved tabs marked. Imports support up to 256 MiB of uncompressed
  data and 10,000 ZIP entries. Encrypted archives are unsupported.
- Runtime writes last for one run. Changes in unsaved tabs are lost on reload.

With the web server on port 8175, run `build-tools/env/bin/python tests/project.py`
to check folder import, compilation, graphics and audio. Run
`build-tools/env/bin/python tests/library.py` for IndexedDB, ZIP and resource editors.
