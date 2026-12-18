# Visualizzatore Mandelbrot — spec di ricreazione

Descrizione concisa ma sufficiente perché un altro LLM (o sviluppatore) ricrei il
programma da zero. Riferimento: pacchetto `mandelbrot/` + shim `mandel.py`.
Ogni modifica al sorgente DEVE aggiornare anche questa spec (vedi `AGENTS.md`).

Convenzioni: `cpu|cuda|metal|vulkan` = valori di `_ACTIVE`; `Cpu/Cuda/...`
capitalizzato = label toolbar; `CUDA/METAL/VULKAN` upper-case = prefisso di
`backend()` (CPU resta `CPU`); `f32/f64` sempre minuscoli; `FMA`/`ULP` sempre
maiuscoli; decimali col punto; unità `ms/s/px/pt`.

Struttura in ordine di costruzione (§1→§12): stack → matematica → palette → MI →
backend → implementazione (§6.1–§6.4) → pipeline → UI → file → benchmark →
build → gotchas (§12.1–§12.6).

**Parità UI tra env (root `AGENTS.md` §1.6, vincolante):** tutte le
versioni (windows-c, windows-python, macos-swift, macos-python, linux-c)
devono avere la stessa UI visibile: stesse finestre/dialoghi, stessi
controlli nello stesso ordine con stessi pulsanti, label, tooltip,
default e regole di abilitazione, stessi menu/scorciatoie (mappate alla
piattaforma), stessi formati di stato/risultato e stesse traduzioni
EFIGS in 5 lingue. Le dimensioni possono seguire chrome/font di
piattaforma, l'inventario dei controlli e i testi no. Deviazioni
ammesse solo se forzate dalla piattaforma e registrate negli `AGENTS.md`
di env (qui: §6/deviazioni documentate). Un controllo mancante,
extra o rinominato è un bug verso la SPEC.

## 1. Stack e architettura
- Pacchetto Python 3.14 `mandelbrot/` + shim `mandel.py`: GUI `tkinter`,
  rendering su 1 di 4 backend selezionabili — CPU (numpy/Numba), CUDA (CuPy
  `RawKernel`), Metal (pyobjc), Vulkan (wgpu/wgpu-native) — con fallback CPU;
  Pillow per PNG. `mandel.py` resta l'entry point (re-export + `main()`) così
  `mandelbrot.spec`, `build_app.py` e `make_icon.py` sono invariati.
  Moduli: `config` (costanti), `palette` (PALETTES/make_lut puri), `state`
  (tutti i mutabili ex-globali + `apply_palette`), `mem` (query memoria),
  `cpu`/`cuda`/`metal`/`vulkan` (backend), `engine` (dispatch `compute()` +
  warmup), `app` (`MandelbrotApp` + `main`). I moduli leggono/scrivono lo
  stato come `S.NOME` (`from . import state as S`); `mem` importa `cuda` lazy
  dentro la funzione (niente cicli import); `metal` riusa `_fmt_lut` da `cuda`.
  (v7.0.1: audit post-split degli import — ogni `NameError` uccideva il worker
  al primo frame del backend corrispondente, con UI apparentemente bloccata.)
  Backend non disponibili restano visibili in toolbar ma disabilitati (grigi).
- Render su thread worker, UI mai bloccata (§7).
- Metodi di `MandelbrotApp` (in `mandelbrot/app.py`) raggruppati per funzione:
  UI, vista, controlli, pipeline, file, foto, benchmark.
- Versione in due punti che devono coincidere: costante `VERSION = "X.Y.Z"`
  in `mandelbrot/__init__.py` (titolo + JSON zona + Help) e header
  `# VERSIONE: X.Y.Z` dello shim `mandel.py` (letto da `mandelbrot.spec`/
  `build_app.py` per EXE/.app/zip). `HISTORY` (ultime 10) vive in
  `mandelbrot/__init__.py`. Incremento/STORICO: vedi `AGENTS.md`.
- Dipendenze: numpy (sempre); Numba (opzionale, altrimenti fallback numpy
  single-core); CuPy (CUDA); pyobjc (Metal); wgpu (Vulkan); Pillow (PNG, icona).

## 2. Matematica del rendering
Comune alle 4 vie (differenze solo di 1–2 ULP, vedi §12.2–§12.3).
- Escape `z = z*z + c`, `|z|^2 > 4`; punti mai fuggiti = nero.
- Julia mode (v7.7.0, SPEC §2.1/§2.5): `z0` = pixel, `c = (jcx, jcy)` fissa
  (default `-0.7 + 0.27015i`); l'early-out cardioide/bulbo NON si applica mai;
  benchmark sempre in Mandelbrot (workload fisso SPEC §6.1).
- Interior analitico prima del loop (stesso su CPU/GPU, salta le `mi`
  iterazioni): bulbo periodo-2 `|c+1| <= 0.25` (`d2 = (x0+1)^2 + y0^2 <= 0.0625`)
  e cardioide `|1 - sqrt(1-4c)| < 1` (forma senza complessi
  `R < 2*sqrt(0.5*(R+A))`, `A = 1-4*Re(c)`, `R = |1-4c|`, con prefiltro
  bounding-box).
- GPU: iterazione in coordinata spostata `w = z - cx` (solo parte reale).
- Coloring smooth identico CPU/GPU e a SPEC §2.1: `it` conta gli update
  (1-based, prima fuga -> `it == 1`), `nu = it + 1 - log2(0.5*ln(mag))`
  (`mag = |z|^2` alla fuga, `> 4`), `t = clip(nu/mi,0,1)^0.35`.
  Solo `mag == 0` resta nero (mai fuggiti).
- LUT 256x3 condivisa: `make_lut` = `linspace(0,1,256)` float64,
  `np.interp` per canale, `*255`, clip, `uint8`. Indice =
  `(t*255).astype(uint8)` = troncamento (non `round`).
  `log2/log` libm-vs-device differiscono di 1–2 ULP → al massimo 1 entry LUT.
- LUT nel kernel: CUDA/Metal una `constant` per palette incorporata nel
  sorgente; Vulkan un unico buffer `storage` con tutte le palette concatenate
  (`lut[pal*256+idx]`, colori packed `0x00RRGGBB` perché WGSL non ha `u8`).

## 3. Palette
Registro `PALETTES` (fonte unica): 7 palette x 5 stop come SPEC §2.4 normativa
(root `AGENTS.md`); ordine = indice kernel (0 fuoco, 1 ghiaccio, 2 termal,
3 ocean, 4 violet, 5 desert, 6 forest). UI, config e LUT kernel sono generati
da qui. Default `fuoco`. Stops a t = 0, .25, .5, .75, 1 (valori 0-255):

| palette  | R | G | B |
|---|---|---|---|
| fuoco | 0,170,255,255,255 | 0,20,120,220,255 | 0,0,0,90,225 |
| ghiaccio | 0,0,0,130,240 | 0,35,130,215,255 | 0,110,220,255,255 |
| termal | 0,75,195,250,252 | 0,10,25,135,250 | 0,105,85,30,180 |
| ocean | 0,0,0,85,235 | 0,40,120,200,250 | 0,95,175,225,255 |
| violet | 60,210,120,0,210 | 0,0,40,200,255 | 80,190,220,230,255 |
| desert | 0,95,185,235,255 | 0,50,110,190,245 | 0,10,40,110,220 |
| forest | 55,115,95,60,205 | 32,78,125,170,235 | 12,32,45,70,175 |

## 4. Iterazioni (MI)
- Auto (default, formula unica condivisa col benchmark):
  `auto_mi(half) = int(max(50, min(50000, 2000*(1 + log10(1.5/max(half,1e-12))))))`.
  Vista iniziale (`half = 1.5`) → 2000; default benchmark
  (`half = 5.226737155905588e-05`) → 10915; `half = 5.2e-05` → 10920.
- Manuale (parità SPEC §2.3/§5.6): spinner (commit su Invio/FocusOut/
  frecce; intero con clamp 50...50000 come windows-c; testo non numerico:
  messaggio in status bar + ripristino) e tasti `+`/`-` = ±50 (`change_mi`: clamp 50...50000).
  Se l'auto è attiva, prima si congela sul valore corrente (= passaggio
  a manuale). In auto lo spinner è disabilitato ma mostra il valore
  corrente; uscendo dall'auto, `mi` si congela sul valore auto corrente.
  Reset ripristina `mi = MI0 = 200` + auto.
- Canvas sotto `MIN_DIM = 50` px è invalido → si usa 1280x720.

## 5. Backend e precisione
- Rilevamento all'avvio in ordine di preferenza: CUDA > Metal > Vulkan > CPU
  (`_BACKENDS_OK`, `_ACTIVE` stringa `cpu|cuda|metal|vulkan`); default = primo
  disponibile (`_default_backend()`); `compute` dispatcha su `_ACTIVE`.
- Toolbar "Motore": 4 `Radiobutton` nello stesso `Frame`, senza `variable`
  (Tk non li raggruppa da solo; la mutua esclusione è manuale via
  `.select()`/`.deselect()`); non disponibili = `state="disabled"`.
- `backend()`: GPU → `_ACTIVE.upper() + " " + _PREC` (es. `CUDA f32`);
  CPU → `"CPU " + _PREC + " multi-core"` col kernel Numba parallelo,
  `"CPU " + _PREC + " single-core (numpy)"` col fallback. La scelta segue
  `_NUMBA_OK[_PREC]` (per precisione, come `compute_cpu`), non il solo import;
  prima del warmup i render usano davvero il fallback → `single-core`.

| backend | f32 | f64 (condizione) |
|---|---|---|
| cpu | sì | sì, sempre (anche fallback numpy, senza check Numba) |
| cuda | sì | sì, solo se il kernel f64 compila (`_KERNEL_F64 is not None`) |
| metal | sì | sì via DS (double-single) se il kernel DS compila (`_METAL_DS_OK`) |
| vulkan | sì | mai (f32-only) |

- GPU multipla: dropdown `GPU:` nella 2a riga toolbar, contenuto per motore
  attivo (nascosto se il motore ha <= 1 GPU). CUDA: device da `_CUDA_DEVICES`
  (`gpu1`/`gpu2`/...) + voce `Entrambe (split)` (v6.2): spartisce ogni
  render in bande orizzontali sulle prime 2 CUDA con rapporto fisso
  (v6.2.5: dropdown 33% 66% / 50% 50% / 66% 33% + label corrente;
  calibrazione automatica solo su richiesta col pulsante ricampiona);
    kernel con offset `row0` (bit-identico al single), buffer device separati
    per banda (`_CUDA_SPLIT_BUFS`), cucitura su host pinned, fallback single
    in errore; sotto 32 px di altezza resta single (soglia tecnica). Render
    interattivi, full, foto NxN e benchmark (v6.2.4) usano lo split;
    warmup resta sul device scelto. Selezione singola esce dallo split
    (v7.1.2: anche il ritorno sulla gpu di partenza, che col vecchio check
    `_pos == _CUDA_DEV` veniva ignorato col menu che tornava su Entrambe);
    reset torna a gpu1. Diagnostica in Informazioni: rapporto + `mai
    eseguita` (calibrazione on-demand mai lanciata) / `in corso` / esito
    parity. Titolo/stato con entrambi i nomi (`hw_name`).
   Selezioni persistite (`cuda_device`, `cuda_split`, `cuda_split_ratio`,
   `vulkan_adapter`). Vulkan (v5.9.2): adapter fisici backend Vulkan da
   `_VULKAN_ADAPTERS` (deduplicati per vendor/device, default = ex
  high-performance); cambio via `VulkanBackend.select_adapter()` (ricrea
  risorse device-bound sotto lock); warmup 64x64 in background sul nuovo
  device/adapter se il motore è attivo.
- Precisione = settaggio globale unico (default f64 dal v7.11.4, parità
  SPEC §5.2; motore di default CPU). Bottone f64 dinamico
  (`_sync_precision_buttons`, chiamato in `_build_toolbar`/`set_backend`/`reset`;
  `load_config` passa da `_select_backend`/`_select_precision` + sync):
  abilitato solo se il backend corrente supporta f64; passando a backend
  f32-only con f64 attiva si torna a f32; `set_prec` rifiuta f64 non
  supportata. La precisione è applicata dopo il motore al load (vincolo
  d'ordine).
- Allineamento parità UI (v7.11.4, audit 2026-12-18): pulsante Home in
  toolbar, voce View→Match screen aspect (Ctrl+T), acceleratori menu e
  binding Alt+Left/Right, Ctrl+D, Ctrl+Shift+S/E/V/R (Ctrl+S = Save
  zone); default CPU/f64/Auto off (MI manuale 256); reset = sola vista
  iniziale (+c Julia); titolo e status finale in formato SPEC §5.1/§5.4;
  cursore a croce sul canvas; log a sezioni Engine/GPU/selezione/settings.
  Round 2 (stessa versione): export dialog con radio precisione + info
  line engine/mode/palette/iter/campioni (threading `prec` in
  `_export_worker`, staleness su prec scelta) e File>Save image/S diretto
  sul frame corrente; zoom video con radio precisione, progress bar
  determinata e pulsante Open sulla sequenza tenuta; dropdown GPU con
  voce Auto e visibile per ogni backend GPU (Metal incluso, singolo
  device); preview draft a metà per lato + throttle drag 80 ms; zoom
  destro/medio al rilascio (sotto soglia); bounds/maximized persistiti
  e ripristinati se intersecano lo schermo, size iniziale 1152x720; log
  720x480 centrato mono con header opened/OS/runtime; tooltip separati
  per radio engine (t.cpu/t.cuda/t.metal/t.vulkan) e precisione
  (t.32/t.64); benchmark: linea MPixel/s + pulsanti Start (rilancia) ed
  Export CSV nel dialog risultato (finestra SPEC completa resta in
  TODO radice). Undo/Redo con snapshot (v7.12.0): Ctrl+Z/Ctrl+Shift+Z e
  menu **Edit** (Undo/Redo + Cut/Copy/Paste/Select All via eventi
  virtuali Tk) sugli stack Back/Forward — mai duplicati in View;
  snapshot PNG (max 32, solo memoria) + label `backend()` ripristinato
  senza re-render.
- Nota misurata: f32 non accelera il loop di escape (latency-bound); guadagno
  solo sui passi memory-bound (geometria/prefiltro/coloring): 1.6–1.7x
  esterno, 1.07x deep-zoom.

## 6. Implementazione per backend
Comune: matematica §2, 1 px/thread, griglia 16x16 (256 thread), LUT come §2.
Sotto solo scarti + gotcha API.

### 6.1 CPU (numpy/Numba)
- Array di lavoro cacheati per `(w,h,prec)` (offset griglia + real/imag/c/w4 +
  work array, max 6) → nessuna allocazione per render.
- Escape in Numba `@njit(parallel=True)`, `prange` sulle righe, early-exit;
  geometria/interior/coloring in numpy; produce `it[]` + `mag[]`.
- Senza Numba (o self-test fallito per quella precisione): fallback numpy
  single-core, `backend()` = `CPU f32/f64 single-core (numpy)`,
  flag `_NUMBA_AVAILABLE = (njit is not None)`, stato per precisione
  `_NUMBA_OK = {"f32": bool, "f64": bool}`.
- f32/f64: array nel dtype target (X/Y restano f64, prodotto con `half` in f64
  poi arrotondato); kernel Numba auto-specializzato `complex64/128`;
  fallback = stessa sequenza di ufunc in parti esplicite (no FMA) anche in f32.
- Self-test all'avvio in thread (4x4 con casi limite vs loop numpy), una
  precisione per volta → fallback numpy automatico per la precisione che
  fallisce. Criterio: f64 bit-identità di `it[]` e `mag[]`; f32 `it[]` esatto +
  `mag[]` entro 1e-2 relativo (FMA Numba-f32 contesto-dipendente, §12.2).
- Warmup Numba di entrambe le precisioni in thread all'avvio.
- Cancellazione cooperativa: vedi §7.

### 6.2 CUDA (CuPy `RawKernel`)
- 1 px/thread, `__launch_bounds__(256)`, block 16x16, grid
  `(ceil(w/16), ceil(bh/16))`, `options=("--use_fast_math",)`; 2 varianti
  f32/f64 dalla stessa sorgente; NVRTC lazy (no `-O3`). Guardia bounds su
  entrambi gli assi (`col >= w || out_row >= bh`). Parametro `row0` (v6.2):
  prima riga della banda per lo split multi-GPU (griglia sulla banda, `row0+ty`
  per il calcolo della coordinata, `out_row=ty` per l'indice nel buffer locale
  alla banda → v6.2.3: fix OOB, prima scriveva a indici assoluti in buffer
  locali). Lancio unico `_cuda_launch_band` per single e split. Handle kernel
   per-device (`_kern_for(dev, use64)`, v6.2.3: no RawKernel condiviso tra
   thread). Parity (v6.2.1): split e single sulla vista bench devono essere
   bit-identici (`_cuda_split_parity`, v6.2.2: pattern-match + ordine invertito);
   in caso di diff lo split si auto-disattiva (rapporto + esito in Help >
   Informazioni, `_cuda_split_diag`). v6.2.5: calibrazione + parity solo su
   richiesta (pulsante ricampiona); rapporto fisso via dropdown (1/3, 50/50, 2/3).
- Scalari = array numpy size-1; indice palette preallocato (`_PAL_IDX`);
  `np.asarray` su array CuPy vietato → `.get()`.
- D2H pinned: `PinnedMemory(size)` + `runtime.memcpy(..., memcpyDeviceToHost)`
  cacheato per dimensione (DMA 1.7x di `.get()` pageable), fallback `.get()`;
  vista numpy via `np.frombuffer` su `ctypes` all'indirizzo `pm.ptr`.
- CuPy 14: niente `MemoryHost` / `Event.elapsed_time` → `PinnedMemory` + `ptr`,
  timing `perf_counter` + sync.
- Warmup all'avvio in daemon: render 64x64 f32 (+ f64 se supportata) → context,
  module load e prime allocazioni fuori dal primo render.

### 6.3 Metal (pyobjc, f32 + DS)
- Kernel MSL `mandel`, threadgroup 16x16 (256, sotto max 1024 di M1),
  grid `(ceil(w/16), ceil(h/16))`.
- Parametri `(cx,cy,half,w,h,mi,pal)` in uno `struct` via `[[buffer(1)]]`
  (né scalari nudi né singoli float); output RGB888 in `[[buffer(0)]]`.
- H2D/D2H: `buf.contents().as_buffer(N)` (memoryview C-level, circa 0.01 ms;
  la varlist non è bytes-like).
- Deterministico (2 run bit-identici). Misurato 12–30x la CPU su M1.
- Kernel `mandelDS` (v7.11.3): 64-bit emulato double-single (Apple Silicon
  senza FP64) — coppie hi/lo con termini d'errore di Dekker, libreria
  compilata con fast-math disattivata (`setFastMathEnabled_(False)`, senza
  i termini `lo` collassano a 0); parametri DS via `[[buffer(1)]]` separato.
  Disponibilità: `S._METAL_DS_OK` (pipeline compilata) → `_gpu_supports_f64`.
- Gotcha: `fmin/fmax/pow/sqrt/log2/log` (senza `f`); `half` è tipo riservato →
  campo `hs`; puntatori con address space esplicito (`device`/`constant`);
   `setBuffer:offset:atIndex:` = `(buffer, offset, index)` → `(pbuf, 0, 1)`;
   compute sincrono (`commit` + attesa + read) + `Lock`; attesa = completed
   handler + `threading.Event` con deadline `METAL_TIMEOUT_S = 30` s
   (v7.2.1, prima `waitUntilCompleted()` bloccante: una GPU impallassi dava
   hang infinito); fallimento → `cmd.error()` nel dettaglio →
   `RuntimeError`. Gotcha (v7.2.1): i valori grezzi di `status()` NON sono
   confrontabili — l'enum cambia tra versioni macOS (su macOS 26
   `Completed = 4`, su versioni precedenti `5`): mai `if st == 5`.

### 6.4 Vulkan (wgpu 0.32, f32-only)
- Shader WGSL `main`, workgroup 16x16 (256), dispatch
  `(ceil(w/16), ceil(h/16))`. Lib nativa nella wheel, nessuna runtime esterna;
  funziona su AMD/NVIDIA/Intel.
- Vincoli WGSL: output e LUT = `array<u32>` packed `0x00RRGGBB` (unpack numpy
  `(h,w,3)` via shift al readback); parametri in 2 uniform
  (`vec4<f32>` cx,cy,half + `vec4<i32>` w,h,mi,pal); LUT storage concatenata;
  built-in senza `f`; `var`/`let`; `break` ultimo del blocco.
- Deterministico (2 run bit-identici, verificato su AMD 780M).
- H2D `queue.write_buffer` (buffer persistenti `UNIFORM|COPY_DST`); D2H
  `queue.read_buffer` (buffer `STORAGE|COPY_SRC`); `queue.submit([enc.finish()])`
  + `Lock` (sincrono).
- Selezione adapter (v5.9.2): enumera gli adapter, tiene uno per GPU fisica
  con `backend_type == "Vulkan"` (scarta dupe D3D12/OpenGL/WARP); default =
  ex high-performance; `select_adapter()` ricrea device/pipeline/buffer
  sotto il lock esistente (mai in gara con `compute`).
- API "WebGPU-style": `gpu.enumerate_adapters_sync()`,
  `gpu.request_adapter_sync(power_preference="high-performance")` (solo per
  individuare il default),
  `adapter.request_device_sync()`, `create_shader_module(code=...)`,
  `create_compute_pipeline(layout="auto", compute=ProgrammableStage(...))`,
  `create_buffer(size=, usage=)` / `create_buffer_with_data(data=, usage=)`
  (keyword, non descrittore), `create_bind_group(layout=, entries=
  [BindGroupEntry(binding=N, resource=buf)])`, layout da
  `pipe.get_bind_group_layout(0)`; bundle via `collect_all(wgpu/cffi)` +
  `hiddenimports wgpu.backends.wgpu_native`.

## 7. Pipeline (asincrona, latest-wins)
- Worker daemon + `Condition` + slot job singolo; request in coda collassano
  sull'ultimo. Durante il benchmark il worker scarta i job E il ricalcolo NxN
  e' sospeso (`take_photo` rifiuta, `_maybe_full` non lancia, pendenti
  cancellati: niente contesa col thread bench sullo stesso device, su GPU
  display evita TDR/reset e conteggi crollati). Bench chiesto durante una
  foto parte accodato a fine ricalcolo (`_bench_after_photo`); a fine bench
  la vista si rinfresca con la scala persistente (`recalc_scaled`).
- `_submit`: `self._gen += 1; _GEN[0] = self._gen` (`_GEN` =
  `np.zeros(1, int32)`); worker scarta il frame se `_GEN[0] != gen` prima di
  `frames.put` (mostrato poi da `_poll`).
- Cursore `watch` durante il render interattivo (`_worker_loop`), tolto in
  `_show()`; se il frame e' scartato come obsoleto il watch si toglie solo
  se non c'e' lavoro piu' nuovo in coda (v7.1.4: prima restava appeso).
  Il watch va su root + canvas (`_busy_on`/`_busy_off`, v7.1.5): su macOS
  il cursore del solo toplevel non si propaga al canvas sotto il puntatore
  (invisibile durante il render, poi appeso fino al primo movimento).
- Cancellazione cooperativa solo CPU: Numba ogni banda (16 bande totali,
  `band = ceil(h/16)`; check Python tra bande — check in-kernel inaffidabile
  per hoisting in `prange`, §12.4); fallback numpy ogni iterazione.
  `my_gen = 0` disattiva il check (uso interno benchmark).
  GPU non cancellabile (render tipico sotto 160 ms), solo scarto post-render.
- `request_render`: preview immediata `max(w//div,16)` con `div = 8` se CPU
  (draft leggero durante l'interazione), `div = 4` su GPU; poi full dopo
  500 ms solo se vista invariata. Poll UI ogni 30 ms (`after`), resize `NEAREST`.

## 8. UI e interazione
### 8.1 Vista e navigazione
- Avvio: centro `(-0.5, 0)`, `half = 1.5`, canvas 1280x720 (16:9); asse y scalato `h/w`;
  clamp `half >= MIN_HALF = 1e-12`.
- Rotella x1.43/x0.7 al cursore (parità SPEC §5.5: 0.7/1.43 sulla
  larghezza complessa); click x2 al cursore; click destro x0.5 al
  cursore (due dita sul trackpad; bind su `ButtonPress-2/3`); soglia
  drag-vs-click 5 px euclidei dalla pressione (v7.6.0, parità SPEC §5.5);
  trascinamento = pan (la vista resta interattiva, niente throttle 80 ms:
  bozza leggera via `request_render`); `r` = reset, `s` = dialog export,
  frecce = pan di 1/10 della vista (`Shift`: 1/100), `+`/`-` = iterazioni
  ±50 con clamp 50...50000 (l'auto si congela prima sul valore corrente);
  tutti legati alla finestra con guardia `_typing()` che li ignora col
  focus su una `Entry` (SPEC §5.6; il click sul canvas prende il focus).
- `r` = reset; `s` = dialog export; `Ctrl+S` = dialog export;
  `Ctrl+O` = carica zona; `Ctrl+B` = benchmark; `F1` = informazioni;
  frecce = pan di 1/10 della vista (`Shift`: 1/100, v7.6.0 parità SPEC §5.6).
  `Ctrl+J` = Julia on/off (v7.7.0); `Esc` = annulla back-to-set/video (v7.7.0).

### 8.2 Layout, titolo, status
- Toolbar riga 0 (ordine SPEC §5.2, senza Home: niente back-to-set):
  `Reset`, `Benchmark`, `Iterations:` + spinner (50...50000 passo 50,
  commit su Invio/FocusOut/frecce, clamp SPEC; prima entry + `±1000`) +
  `Auto`, `Palette:` (dropdown dal registro, parità SPEC §5.2),
  `AA:` (1x/2x/4x/8x, scala persistente) + `Ricalcola` (v7.6.0).
  Riga 1: `Motore:` (4 radio + dropdown `GPU:` con device/adapter del
  motore attivo, se > 1) / `Precisione:` (2 radio `f32`/`f64`, label
  invariate: deviazione SPEC registrata in `QUESTIONS.md`). Poi canvas,
  poi status bar
  (live a sinistra + hint statico SPEC §5.2 a destra, grigio 8 pt, v7.6.0).
  Il cambio motore riporta la scala antialias a `1x1` (v7.1.4).
  Font `TkDefaultFont/TkTextFont/TkMenuFont` 13 pt.
  Tooltip hover su tutti i controlli toolbar (helper `Tooltip`, testi `t.*`
  in 5 lingue, v7.6.0); le voci menu non possono averne in Tk (deviazione
  registrata in `QUESTIONS.md`).
   Menu File (ordine SPEC §5.3, v7.6.0): `Carica zona...` (Ctrl+O),
   `Salva zona`, `Salva zona con nome...`, separatore,
   `Salva immagine... (Ctrl+S)` (dialog export: preset
   dimensione + AA + progress/Annulla, v7.6.0), separatore,
   `Benchmark... (Ctrl+B)` (v7.6.0, parità col
   menu File di windows-c), separatore, `Esci`.
   Menu View (v7.7.0 fase 2): Back/Forward (history 200, push azzera forward,
   voci abilitate solo se c'e' storia), separatore, `Julia mode (Ctrl+J)`
   (checkbutton sullo stato), separatore, `Save favorite zone...` (dentro
   `~/.mandelbrot/zone/`, prefisso imposto), `Favorite zones` (sottomenu
   ricostruito all'apertura, `(none)` se vuoto), `Delete favorite` (stessa
   lista). Menu Generate (v7.7.0): `Screenshot...` (= export esistente),
   `Zoom video...` (frame 60/120/240/480, fps 24/30/60, AA come-vista/1x/2x/4x/8x;
   ease-out + MI auto per frame, PNG `f%04d.png` in `mandelf-video-*`,
   MP4 `mandelf-zoom.mp4` via ffmpeg H.264 o PNG mantenuti), separatore,
   `Back to set...` (120 frame @~30fps con ease-out, scala logaritmica
   + centro lineare, AA vista, `Esc` interrompe). Menu Help: aggiunge
   `Log / diagnostics...` (v7.7.0: header ambiente + ring 200 righe, copia). Su macOS (v7.9.1): menu costruito una sola volta all'avvio (Tk/Aqua ha gia' una sola menu bar nativa: niente duplicati); bind `<Command-*>` (= Ctrl di Windows, SPEC root §1.6) e label dei menu con `Cmd+` al posto di `Ctrl+`/`Strg+` (solo `sys.platform == "darwin"`). Drag istantaneo (v7.9.1, parita' windows-c 7.9.0): a ogni move di drag l'immagine sul canvas e' spostata del delta mouse (`canvas.move` sull'item corrente), poi preview/full sostituiscono il frame. Zoom trackpad (v7.9.2): su Darwin `on_wheel` accetta al massimo uno step ogni 90 ms (i trackpad generano eventi MouseWheel continui/flood; gli step discreti della rotella restano 0.7/1.43). Da v7.12.1 (Windows/Linux, SPEC §5.5): i delta continui (multipli non interi di 120, touchpad di precisione) scalano il fattore con `wheel_zoom_in_factor` (zoom-in = 0.7^(-delta/120), step discreti invariati 1.43/0.7 per notch); il pinch non e' esposto da Tk/Win32 (nessun binding gesture): deviazione registrata, coperta dalla rotella continua.
   Menu Help: `Istruzioni...` (guida rapida: navigazione, motore/precisione,
   iterazioni, palette, file, foto, benchmark), `Novità recenti...` (ultime 10
   modifiche da tupla embedded `HISTORY`, righe versione/data/descrizione),
   `Lingua` (sottomenu: Sistema + English/Français/Italiano/Deutsch/Español,
   applicata live, persistita in config `language`), separatore, `Informazioni...` (versione, backend/hardware attivi, autore
   Francesco Ferrara `<occhiobello@gmail.com>`, diagnostica CPU/Numba da
   `_numba_diag()`). Dialog `Toplevel` modali centrati via `_modal`. `HISTORY` è embedded (non STORICO commentato, che
   PyInstaller scarta): va aggiornata a ogni bump (voce in testa, max 10).
- EFIGS (v7.4.0, SPEC root §5.13): tutte le stringhe UI in `l10n.py`
  (`STRINGS`, chiavi stabili, 5 tuple ordinate en/fr/it/de/es; l'italiano
  conserva i testi storici, l'inglese e' il fallback). `_()` ovunque nei
  widget/menu/dialoghi/status; `_T()` registra i widget statici per
  l'applicazione live (`_apply_static_texts` + rebuild menu/GPU/title);
  i dialoghi leggono `_()` all'apertura (modali: nessun live-update interno).
  Selezione: `auto` (locale di sistema se EFIGS, senno' inglese) o codice
  esplicito; persistita in config `language`. Formati numerici e nomi file
  invariati (schemi SPEC gia' allineati).
- Titolo: `<appname> v<VER> - <backend()> (<hw>)` (`appname` localizzato:
  `Mandelbrot Set`/`Ensemble de Mandelbrot`/`Insieme di Mandelbrot`/`Mandelbrot-Menge`/`Conjunto de Mandelbrot`)
  + ` - <basename zona>` se presente; ricalcolato a ogni frame in `_show`
  così segue la transizione warmup `single-core` → `multi-core`.
- Status: `<msg> | <backend> · <hw> | <palette> | render: <N> ms`
  (+ ` · single-core: motivo in Help > Informazioni` in rosso se la CPU è
  sul fallback numpy; si auto-cancella al multi-core). Esito warmup in
  `_NUMBA_STATUS` (import/self-test/compilazione/tempo per precisione).
- `Entry` disabilitata: `delete`/`insert` sono no-op → riabilitare prima (§12.6).

### 8.3 Hardware, cursore, tema
- `hw_name()` in cache per backend, senza nuove dipendenze; fallback
  `CPU`/`GPU` su errore o nome vuoto: CPU da registro Windows
  (`ProcessorNameString`) / `sysctl machdep.cpu.brand_string` su macOS /
   `platform.processor()` altrove; CUDA da `getDeviceProperties()` sul device
   selezionato (dropdown GPU, default 0; con più GPU l'ordine può differire
   da `nvidia-smi`); Metal da
   `dev.name` (se callable va invocato); Vulkan dall'adapter selezionato
   (`VulkanBackend.name`, default ex high-performance).
- Benchmark: cursore `watch` in `run_benchmark()`, ripristino in
  `_bench_done()` (unico punto di uscita, anche su errore).
- Ricalcola con scala (pulsante `Ricalcola` + dropdown esplicito
  `1x1`/`2x2`/`4x4`/`8x8`, default `1x1`, dispatcher `recalc_scaled()`):
  la selezione ricalcola subito (trace su `recalc_var`) e resta persistente
  (`_recalc_n()`): `1x1` rifa il rendering della vista corrente
  (`request_render`); NxN ricalcola la vista a NxN per lato. Con scala NxN
  anche il full dopo pan/zoom/MI va in antialiasing (`_maybe_full` chiama
  `take_photo(n)`; la preview draft resta leggera). Richieste durante un
  ricalcolo in corso accodate (`_photo_pending`, latest-wins: `_photo_done`
  rilancia sulla vista corrente).
  box-filter sull'output, unico code-path per tutti i backend dato che la
  GPU colora in-kernel); cursore `watch` durante il calcolo, ripristino in
  `_photo_done()` (unico punto di uscita, anche su errore); all'avvio
  invalida i render interattivi in volo/pendenti (bump `_GEN` + cancella
  il full-timer ritardato) e il risultato e' scartato se vista, dimensione
  canvas, palette, motore o precisione cambiano nel frattempo (snapshot
  esteso con `w,h`, non generazione); `self.pil` aggiornata così `Ctrl+S`
  salva la versione   antialiased. Un ricalcolo alla volta con accodamento latest-wins
  (`_photo_pending`: richieste durante un ricalcolo rilanciano sulla vista
  corrente a fine run). Guardia memoria dinamica (`_photo_mem_ok`, niente
  tetto statico): stima B/px del frame grande per backend (CPU 56/96 f32/f64,
  CUDA 8 host + 3 device, Metal 8 unified, Vulkan 10 host + 4 device) vs RAM
  libera da OS (`GlobalMemoryStatusEx`/`AVPHYS_PAGES`) e VRAM libera da CUDA
  (`memGetInfo`), con margine 25% + 1 GiB mai intaccato; rete di sicurezza a
  128 Mpx solo se la query fallisce; `MemoryError` -> errore pulito;
  workspace CPU gigante rimosso dalla cache `_CPU_WS` dopo l'uso (non inquina
  gli entry interattivi).
- Tema: Button/Checkbutton/Radiobutton nativi (mai colorati: su macOS
  degradano a flat illeggibili, lezione 5.4.2); colore solo su Label/Frame:
  status bar e barra accento (3px sopra il canvas) nel colore del motore
  (`BACKEND_FG`: CPU `#1f6feb`, CUDA `#2ea44f`, Metal `#8957e5`, Vulkan
  `#d97706`), titoli dialog Help colorati, errori in rosso `#e5534b`.
  Dialog benchmark: testo di sistema; accenti OK/KO `#2ea44f`/`#e5534b`,
  divisore `#8a8a8a`; grafico: griglia `#a0a0a0`, assi/divisore `#8a8a8a`.
  Solo UI, nessun effetto sul rendering.
- Reset: vista + `mi = 200` + auto + palette `fuoco` + backend default +
  device CUDA 0 + adapter Vulkan 0 + f32 + scala `1x1`. Non tocca benchmark, `view_file`,
  cache hardware.

## 9. File I/O
| file | path | chiavi | note |
|---|---|---|---|
| export PNG (v7.6.0, parità linux-c 7.4.0 / windows-c ExportForm; preset 0 = porzioni schermo v7.8.0, label "Screen Proportions" allineata v7.11.2; custom W×H sempre editabile v7.10.0; telefoni portrait + persistenza + frame View v7.11.0) | dialog `Salva immagine...`: preset dimensione (porzioni schermo 4K lato-lungo-3840 alle proporzioni dello schermo, 1366x768, 1920x1080, 2560x1440, 3840x2160, 7680x2160, telefoni portrait 1080x2400/1272x2772/1440x3168/1080x1920) + campi larghezza × altezza **sempre editabili** (digitando si passa al preset Custom; interi stretti 320...16384 con messaggio in dialog via `parse_custom_size`; ultimo W×H custom persistito in config `exp_custom_w/h` e precompila i campi alla riapertura), AA (Come vista, 1x/2x/4x/8x), progress indeterminata + `Annulla`/Esc su dialog transient non modale (vista resta interattiva, risultato stantio scartato); render su worker (stesso code-path box-filter di `take_photo`, guardia `_photo_mem_ok`, cancellazione CPU via generazione) poi salvataggio con nome `mandelf-{w}x{h}-aa{k}x-{hash}.png`; menu **View → Screenshot frame** disegna sulla vista un rettangolo tratteggiato con le stesse dimensioni/orientamenti dei preset di export (Custom chiede direttamente W×H con `_ask_frame_custom`, 320...16384, precompilato con l'ultimo custom ricordato o la vista; il valore accettato diventa il custom ricordato/persistito — il frame serve a prendere le misure prima dello scatto, da v7.12.2) | `w,h,k` + vista/MI/palette/motore/precisione nello snapshot stantio | dialoghi via `_dialog`/`transient` centrati come gli altri (`_modal` per le opzioni) |
| zona (JSON indentato) | a scelta, default `zone.json` | `app, versione, cx, cy, half, mi, mi_auto, julia, jcx, jcy` (Julia con default Mandelbrot per i file vecchi) | `Carica` ripristina vista+MI+Julia (clamp `half`), rende file corrente (titolo). `Salva zona` voce disabilitata se nessun file corrente; `save_zone()` senza file ricade su `save_as`. |
| config | `~/.mandelbrot/config.json` (v7.3.0; prima `~/mandelbrot/`) | `precision, palette, backend, language, julia, jcx, jcy, cuda_device, cuda_split, cuda_split_ratio, vulkan_adapter, bench` | vista e `view_file` mai persistiti (vecchi valori ignorati); backend legacy `"gpu"` → default, ignoto → default; `cuda_device`/`vulkan_adapter` clampati al range (default 0), `cuda_split_ratio` clampato 0.1–0.9 (default 0.5); salvataggio all'uscita + throttle 1 s (`after(1000)`; `request_render` marca dirty anche per sola vista); v7.3.0: migrazione one-shot — se la nuova config non esiste e la vecchia sì, `config.json` viene copiata in `~/.mandelbrot/` (vecchia cartella non toccata, silenziosa) |

- Avvio sempre da default (insieme intero + MI auto); vista precedente solo via
  `Carica zona...`.
- CLI headless `--shot` (v7.7.1, parità macos-swift 7.7.2 / linux-c `--diag`):
  `mandel.py --shot out.png W H cx cy scale maxIter palette aa [julia [jcx jcy]]`
  (scale = larghezza complessa, palette 0..6, aa 1/2/4/8, MI clamp 50...50000);
  render CPU f64 con AA via box-filter (stesso code-path dell'export), progress
  `shot N%` su stderr, `saved <file>` su stdout, exit 2 su uso errato.

## 10. Benchmark
- Finestra benchmark SPEC §6.1 (dal v7.11.4 round 3): auto-avvio
  all'apertura (niente dialog conferma), info line, preview colorata
  320x180, progress live `{pct}% | {rate}` (aggiornato ≤1/s), risultato
  in MPixel/s + dettaglio, grafico SPEC (sotto), pulsanti Start/Cancel
  (toggle; cancel via flag nel worker) / Export CSV (dopo run riuscita,
  append via dialog) / Close (disabilitato durante la run). Extra
  registrati vs SPEC, mantenuti per compatibilità: checkbox Esperta
  (3 prove da `secs`, vale la migliore completata; errore -> stop,
  FALLITO solo se tutto fallito) e riga codice autenticità copiabile.
  Workload: render colorati `compute()` (non kernel iterations-only
  SPEC — deviazione registrata; riferimenti grafico = `BENCH_REF`
  python convertiti in MPixel/s). GPU in esclusiva per tutta la durata
  (24 s in esperta).
- Default (in `config.json` chiave `bench`, overridibile; vecchia `bench.mi`
  ignorata):

| par | cx | cy | half | w x h | secs | mi |
|---|---|---|---|---|---|---|
| val | -0.7499302568795561 | -0.015139113925433963 | 5.226737155905588e-05 | 960x540 | 8.0 | sempre `auto_mi(half)` = 10915 |

- Metodo di misura (v7.2.0): su GPU (CUDA/Vulkan/Metal) il bench renderizza
  a 2x per lato (4x area: 960x540 -> 1920x1080; clamp 7680, fattore reale =
  `(bw*bh)/(w*h)`) e riporta rps = misurato x4: l'overhead fisso
  per-iterazione (Python, launch, sync) si ammortizza x4; kernel e copie
  restano nella misura (scalano col'area, come lavoro reale dell'app).
  `mi` invariato. La CPU resta 1x (a 4x area sarebbe troppo lenta).
  Pre-warmup boundato (<=50 rendering e <=0.7 s) PRIMA della prima finestra
  di misura: clock GPU, buffer pinned, kernel esatto — tutti fuori dalla
  misura. Le barre "storico" GPU (BENCH_REF) sono rimesurate col metodo 4x
   (v7.2.0: 415.0 / 306.5 / 188.5 / 134.0) e confrontabili con le nuove run;
   la barra CPU resta una misura diretta (la CPU non usa la diluizione).
- Timeout (v7.2.1): niente hang infinito del benchmark.
  1. Metal: `waitUntilCompleted()` bloccante sostituito da completed
     handler + `threading.Event` con deadline `METAL_TIMEOUT_S = 30` s per
     rendering (un render GPU sano dura <1 s); scaduto -> `RuntimeError`
     chiaro ("GPU bloccata?"); buffer fallita -> dettaglio `cmd.error()`.
     (I valori grezzi di `status()` non sono usati: l'enum varia tra versioni
     macOS, veda §6.3.)
  2. App: deadline per-rendering `render_dl()` nel `_bench_worker`
     (pre-warmup E finestra di misura): Metal `METAL_TIMEOUT_S + 5 = 35` s,
     CPU `BENCH_RENDER_LIMIT_S = 180` s (single-core numpy puo' essere
     davvero lento; 180 s distingue 'lento' da 'bloccato'). Sforato ->
     errore, bench FALLITO col dettaglio.
  3. Diagnosi: ogni fallimento (pre-warmup, misura, 0 rendering) appende
     nella cartella config (`~/.mandelbrot/bench.log` da v7.3.0; prima
     `~/mandelbrot/`), troncato a ~200 righe, con timestamp,
     versione, motore+precisione, hw, OS, Python, stato Numba, parametri
     bench e traceback. Silenzioso: un errore nel log non rompe il bench.
  4. `Help > Informazioni` mostra la riga `OS: <platform.platform()>`
     (facilita i report su hardware non collaudato, es. M5).
- Esegue nel modo corrente (motore + f32/f64 di toolbar, GPU/adapter
  selezionato) ma SEMPRE 1x1 fisso (960x540 da config, mai NxN: la scala
  persistente non tocca il bench; su GPU 2x per lato, vedi Metodo sopra);
  CUDA usa buffer proprio (allocato sul
   device scelto), Metal/Vulkan output proprio, CPU memoria numpy. Per gli
   8 s ha la GPU in esclusiva (worker in pausa E ricalcolo NxN sospeso, §7);
   bench sempre 1x1, usa lo split se attivo (v6.2.4, storici confrontabili
   a parita' di selezione); se il device e' occupato/in reset il dialog
   FALLITO lo segnala con hint (riprovare o riavviare).
- Report (in finestra): risultato `{mpix:.1f} MPixel/s` (equivalente 1x
  dopo diluizione x4 su GPU), dettaglio `{frames_eq} frame ({fps} frame/s)
  {w}x{h} AA1x in {secs} s on {hw}`, codice di autenticità (Entry
  copiabile + pulsante `Copia`, extra vs SPEC); errore/cancel →
  dettaglio in finestra + log (`bench.log`), niente dialog separato.
- Valori bench in `config.json` clampati al load (`_load_bench`: secs 1–120,
  w/h 64–7680, half 1e-12–2, cx/cy ±2; malformato → default): niente piu'
  benchmark accorciati da valori spuri.
- Modalità (v7.2.0): la scelta standard/esperta (checkbox in finestra
  benchmark) è memorizzata in `config.json` (`bench_mode`, validata a
  load: solo standard/esperto, altrimenti standard) e ripristinata
  all'apertura.
- Codice di autenticità (v7.1.0, `mandelbrot/expert.py`, tamper-evident NON
  anti-forgery: app open-source/offline, chi ricalcola il codice col
  programma modificato non e' rilevabile; il ritocco dello screenshot si'):
  24 bit rps (centesimi) + 16 bit impronta hw (SHA256 del nome normalizzato:
  minuscole, spazi compattati) + 24 bit checksum SHA256 su
  `rps|hw|backend|prec|versione|mi|secs`. Nessun segreto incorporato.
- Verifica (Help > `Verifica benchmark...`): dialog con codice + nome hw
  digitato (letto dallo screenshot) + resto dei campi (precompilati coi
  default); ricalcolo e verdetto `OK` / `HW DIVERSO` (nome errato o altra
  macchina) / `MANOMESSO` (checksum fallito) / `FORMATO INVALIDO`, con rps
  decodificato e dettaglio.

| barra | valore (MPixel/s) | stile |
|---|---|---|
| `AMD 9900X (storico)` | 3.4 | grigia |
| `4070 Super Vulkan (storico)` | 69.5 | arancione |
| `5070 Ti Vulkan (storico)` | 97.7 | arancione |
| `4070 Super CUDA (storico)` | 158.9 | arancione |
| `5070 Ti CUDA (storico)` | 215.1 | arancione |
| `<backend()> — questa run` | misurato | blu (36,113,163) |

  Valori = `BENCH_REF` (rendering/s) × w×h/10^6 alla risoluzione bench.
  Grafico SPEC §6.1: Canvas 616x216, margini L132/R56/T22/B24, titolo
  `Confronto prestazioni (MPixel/s)`, max×1.15, griglia a 0/½/max,
  barre ordinate desc altezza min(22, row×0.62), valore a fine barra.

## 11. Build dell'app (multipiattaforma)
One-dir self-contained, nessuna dipendenza per l'utente tranne driver/runtime
CUDA (solo per CUDA; Vulkan bundled).

| piattaforma | app (disco di sistema, temp) | distributivo (progetto `dist/`) | GPU |
|---|---|---|---|
| Windows | `mandelbrot_dist/MandelF/MandelF.exe` + `_internal/` | `windows-python/dist/MandelF-python-<ver>-win64.zip` | Vulkan bundled; CUDA solo con driver+runtime utente (cuda-pathfinder: `CUDA_PATH`/PATH/Program Files) |
| macOS | `mandelbrot_dist/MandelF.app` (firma ad-hoc) | `macos-python/dist/MandelF-python-<ver>-arm64.dmg` (staging `mandelbrot_dmg` + link `/Applications`, `hdiutil UDZO`) | Metal + Vulkan bundled |
- Primo avvio su macOS: firma ad-hoc non notarizzata → Gatekeeper blocca;
  tasto destro (Ctrl-clic) su `Mandelbrot.app` → Apri → Apri, oppure
  `xattr -cr /Applications/Mandelbrot.app` (nota anche nel README).

- Script unico `build_app.py`: icona → PyInstaller (`mandelbrot.spec`,
  `--workpath mandelbrot_build` + `--distpath mandelbrot_dist` in temp) →
  post (verifica + zip/dmg) → cleanup. Intermedie `build/` mai nel progetto
  (lento su share di rete).
- Ricetta `mandelbrot.spec`: entry `mandel.py` (shim) + pacchetto `mandelbrot/`
  seguito automaticamente da PyInstaller; comune `collect_all(numba/llvmlite)`,
  `PIL._tkinter_finder`, escluse `torch/matplotlib/IPython/pytest/scipy`;
  win32 `collect_all(cupy)` (solo moduli, no DLL CUDA) +
  `collect_all(wgpu/cffi)` + `hiddenimports wgpu.backends.wgpu_native`, icona
  `.ico`, versioninfo, hook `hook_dlldir.py` (`os.add_dll_directory` su EXE +
  `_internal`); filtro `binaries` anti-bloat win32 (via directory `nvidia/`/
  `torch/`/`scipy.libs` + nomi DLL runtime note: il runtime CUDA resta
  installazione utente, trovato via cuda-pathfinder); darwin `collect_all(objc/Foundation/Metal)` +
  `collect_all(wgpu/cffi)`, `libomp.dylib` da `torch/lib`, `BUNDLE` (icona
  `.icns`, bundle_id, plist).
- Ritenzione: `KEEP_N = 2` versioni per piattaforma in `dist/` (zip e dmg
  separatamente; rimozione automatica delle più vecchie per numero di
  versione, anche a 2 parti es. `v6.0`).
- Icona `make_icon.py`: render 1024x1024 (CPU f64, `termal`, `mi = 800`,
  via `mandelbrot.cpu` dallo shim `mandel`) →
  `icon_src.png` + `mandelbrot.ico` (16,24,32,48,64,128,256) + su macOS
  `mandelbrot.icns` via Pillow. Versione distributivi dall'header `# VERSIONE`
  (§1). Processo/ritenzione/gitignore: vedi `AGENTS.md`.

## 12. Note tecniche (gotchas)
### 12.1 LUT come costanti
Passate come buffer device, CuPy le sovrascriveva con l'output → incorporate
nel sorgente (CUDA/Metal) o storage concatenato (Vulkan, §2).

### 12.2 FMA numpy (critica per bit-identità)
`np.square` su complessi è compilato con FMA (build SIMD-dipendente), Numba
senza fastmath no → 1 ULP su orbite caotiche, escape diverso su pochi pixel di
bordo. Regola: quadrato in parti esplicite (`a*a-b*b`, `2*a*b`, ufunc singoli)
→ f64 bit-identico. Eccezione f32: Numba/LLVM contrae in FMA in modo
contesto-dipendente (non riproducibile in numpy) → `it[]` uguale, al massimo 1
entry LUT; per questo il self-test f32 usa `it[]` esatto + `mag[]` entro 1e-2.

### 12.3 Associatività IEEE
Riordinare `*`/`/` cambia l'arrotondamento: `cx + half*X/s` non è bit-identico
a `cx + half*(X/s)`. Conservare l'ordine e verificare col gate multi-zona.

### 12.4 Memoria Numba + cancellazione
In `prange` la lettura cross-thread non è affidabile (hoisting) → check di
cancellazione solo a livello Python tra bande (§7). Inoltre: niente
`break`/`continue` in `prange` (uccide parallelismo); `cache=True` inutile
(modulo rinominato a ogni load; paga il warmup); nessun ufunc `fma` in Numba.

### 12.5 Gate di correttezza (soglie per coppia)
| coppia | criterio |
|---|---|
| CPU f64/f32 vs riferimento (`<zona>_cpu.npy` / `<zona>_cpu_f32.npy`) | bit-identico |
| CUDA f32/f64 vs `<zona>_gpu_f32/_gpu_f64.npy` | bit-identico |
| CPUf64 vs CUDAf64 | al massimo 2% pixel con diff > 8 (bordo + ULP libm-vs-CUDA) |
| Metal f32 | bit-identico a `<zona>_metal_f32.npy` + 2 run identiche + scarto vs CPUf32 entro `max(2%, 1.5x CPUf32-vs-CUDAf32)` (gold CUDAf32 = righello nube f32) |
| Deep-zoom f32 (Numba/CUDA/Metal/Vulkan) | 10–25% pixel di bordo divergono per FMA: atteso, non difetto |

### 12.6 Tkinter
`delete`/`insert` su `Entry` disabilitata sono no-op → `state="normal"` prima.
- Note operative (versionamento, GPU condivisa con llama.cpp, benchmark
  bounded/A-B, warmup clock dopo pause > 10 s): vedi `AGENTS.md`.
