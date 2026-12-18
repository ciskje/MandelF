"""EFIGS UI strings (SPEC 5.13). Italian tables carry the historical UI text;
English is the fallback for missing keys. Order per key: en, fr, it, de, es."""

CODES = ("en", "fr", "it", "de", "es")
NAMES = ("English", "Français", "Italiano", "Deutsch", "Español")

_code = "en"


def set_lang(code):
    """Resolve 'auto'/unknown to a supported code ('en' fallback)."""
    global _code
    if code == "auto" or not code:
        try:
            import locale
            loc = (locale.getdefaultlocale()[0] or "")[:2].lower()
        except Exception:
            loc = ""
        code = loc if loc in CODES else "en"
    _code = code if code in CODES else "en"


def get_code():
    return _code


def _(key):
    row = STRINGS.get(key)
    if not row:
        return key
    try:
        i = CODES.index(_code)
    except ValueError:
        i = 0
    return row[i] if i < len(row) and row[i] else row[0]


def _e(en, fr, it, de, es):
    return (en, fr, it, de, es)


STRINGS = {
    # toolbar / labels
    "m.motore": _e("Engine:", "Moteur :", "Motore:", "Engine:", "Motor:"),
    "m.palette": _e("Palette:", "Palette :", "Palette:", "Palette:", "Paleta:"),
    "m.prec": _e("Precision:", "Précision :", "Precisione:", "Präzision:", "Precisión:"),
    "m.iter": _e("Iterations:", "Itérations :", "Iterazioni:", "Iterationen:", "Iteraciones:"),
    "m.aa": _e("AA:", "AA :", "AA:", "AA:", "AA:"),
    "m.auto": _e("Auto", "Auto", "Auto", "Auto", "Auto"),
    "m.bench": _e("Benchmark", "Benchmark", "Benchmark", "Benchmark", "Benchmark"),
    "m.home": _e("\u21a9 Home", "\u21a9 Accueil", "\u21a9 Home", "\u21a9 Start", "\u21a9 Inicio"),
    "m.reset": _e("Reset", "Réinitialiser", "Reset", "Zurücksetzen", "Restablecer"),
    "m.gpu": _e("GPU:", "GPU :", "GPU:", "GPU:", "GPU:"),
    "m.ricalcola": _e("Recalculate", "Recalculer", "Ricalcola", "Neu berechnen", "Recalcular"),
    "m.split": _e("Both (split)", "Les deux (split)", "Entrambe (split)", "Beide (Split)", "Ambas (split)"),
    "m.status0": _e("rendering...", "rendu...", "render...", "rendere...", "generando..."),
    # app title
    "app.name": _e("Mandelbrot Set", "Ensemble de Mandelbrot", "Insieme di Mandelbrot",
                   "Mandelbrot-Menge", "Conjunto de Mandelbrot"),
    # iterations: invalid-value message for the spinner
    "mi.invalid": _e("Invalid MI: integer 50 to 50000", "MI invalides : entier 50 à 50000",
                     "MI invalidi: intero tra 50 e 50000", "Ungültige MI: Ganzzahl 50 bis 50000",
                     "MI inválidas: entero entre 50 y 50000"),
    # menus
    "m.file": _e("File", "Fichier", "File", "Datei", "Archivo"),
    "m.edit": _e("Edit", "Édition", "Modifica", "Bearbeiten", "Editar"),
    "m.cut": _e("Cut", "Couper", "Taglia", "Ausschneiden", "Cortar"),
    "m.paste": _e("Paste", "Coller", "Incolla", "Einfügen", "Pegar"),
    "m.selectall": _e("Select All", "Tout sélectionner", "Seleziona tutto",
                      "Alles auswählen", "Seleccionar todo"),
    "m.saveimg": _e("Save image...", "Enregistrer image...", "Salva immagine...",
                    "Bild speichern...", "Guardar imagen..."),
    "m.loadzone": _e("Load zone...", "Charger zone...", "Carica zona...", "Zone laden...", "Cargar zona..."),
    "m.savezone": _e("Save zone", "Enregistrer zone", "Salva zona", "Zone speichern", "Guardar zona"),
    "m.savezoneas": _e("Save zone as...", "Enregistrer zone sous...", "Salva zona con nome...",
                       "Zone speichern unter...", "Guardar zona como..."),
    "m.exit": _e("Exit", "Quitter", "Esci", "Beenden", "Salir"),
    "m.help": _e("Help", "Aide", "Help", "Hilfe", "Ayuda"),
    "m.instr": _e("Instructions...", "Instructions...", "Istruzioni...", "Anleitung...", "Instrucciones..."),
    "m.recent": _e("Recent changes...", "Nouveautés...", "Novità recenti...", "Neuigkeiten...", "Novedades..."),
    "m.verify": _e("Verify benchmark...", "Vérifier benchmark...", "Verifica benchmark...",
                   "Benchmark prüfen...", "Verificar prueba..."),
    "m.about": _e("About...", "À propos...", "Informazioni...", "Über...", "Acerca de..."),
    # v7.7.0 fase 2: View / Generate / favorites / log
    "m.view": _e("View", "Vue", "Visualizza", "Ansicht", "Vista"),
    "m.undo": _e("Undo", "Annuler", "Annulla", "Rückgängig", "Deshacer"),
    "m.redo": _e("Redo", "Rétablir", "Ripeti", "Wiederholen", "Rehacer"),
    "m.back": _e("Back", "Retour", "Indietro", "Zurück", "Atrás"),
    "m.forward": _e("Forward", "Avant", "Avanti", "Vor", "Adelante"),
    "m.julia": _e("Julia mode", "Mode Julia", "Modalità Julia",
                  "Julia-Modus", "Modo Julia"),
    "m.aspect": _e("Match screen aspect", "Adapter à l'écran", "Adatta allo schermo",
                   "Seitenverhältnis anpassen", "Ajustar a la pantalla"),
    "m.frame": _e("Screenshot frame", "Cadre de capture", "Frame screenshot",
                  "Screenshot-Rahmen", "Marco de captura"),
    "m.frameoff": _e("Off", "Désactivé", "Disattivato", "Aus", "Desactivado"),
    "m.savefav": _e("Save favorite zone...", "Enregistrer zone favorite...",
                    "Salva zona favorita...", "Lieblingszone speichern...",
                    "Guardar zona favorita..."),
    "m.favzones": _e("Favorite zones", "Zones favorites", "Zone favorite",
                     "Lieblingszonen", "Zonas favoritas"),
    "m.delfav": _e("Delete favorite", "Supprimer un favori", "Elimina favorito",
                   "Favorit löschen", "Eliminar favorita"),
    "m.none": _e("(none)", "(aucune)", "(nessuna)", "(keine)", "(ninguna)"),
    "m.generate": _e("Generate", "Générer", "Genera", "Erzeugen", "Generar"),
    "m.shot": _e("Screenshot...", "Capture d'écran...", "Istantanea...",
                 "Bildschirmfoto...", "Captura..."),
    "m.video": _e("Zoom video...", "Vidéo zoom...", "Video zoom...",
                  "Zoom-Video...", "Vídeo zoom..."),
    "m.backset": _e("Back to set...", "Retour à l'ensemble...", "Torna all'insieme...",
                    "Zurück zur Menge...", "Volver al conjunto..."),
    "m.log": _e("Log / diagnostics...", "Journal / diagnostic...",
                "Log / diagnostica...", "Protokoll / Diagnose...",
                "Registro / diagnósticos..."),
    "m.copy": _e("Copy", "Copier", "Copia", "Kopieren", "Copiar"),
    "m.close": _e("Close", "Fermer", "Chiudi", "Schließen", "Cerrar"),
    "m.lingua": _e("Language", "Langue", "Lingua", "Sprache", "Idioma"),
    "m.langsys": _e("System (default)", "Système (défaut)", "Sistema (predefinito)",
                    "System (Standard)", "Sistema (predeterminado)"),
    # dialogs (shared close button)
    "d.chiudi": _e("Close", "Fermer", "Chiudi", "Schließen", "Cerrar"),
    # status messages
    "st.calib": _e("calibration already running...", "calibration déjà en cours...",
                   "calibrazione gia' in corso...", "Kalibrierung läuft bereits...",
                   "calibración ya en curso..."),
    "st.recalib": _e("recalibrating split...", "recalibrage du split...", "ricalibrazione split...",
                     "Split wird neu kalibriert...", "recalibrando split..."),
    "st.nopil": _e("no image to save", "aucune image à enregistrer", "niente immagine da salvare",
                   "kein Bild zu speichern", "no hay imagen para guardar"),
    "st.saved": _e("saved: ", "enregistré : ", "salvata: ", "gespeichert: ", "guardada: "),
    "st.saveerr": _e("save error: ", "erreur d'enregistrement : ", "errore salvataggio: ",
                     "Fehler beim Speichern: ", "error al guardar: "),
    "st.zsaved": _e("zone saved: ", "zone enregistrée : ", "zona salvata: ", "Zone gespeichert: ", "zona guardada: "),
    "st.zsaveerr": _e("zone save error: ", "erreur d'enregistrement zone : ", "errore salvataggio zona: ",
                      "Fehler beim Zonenspeichern: ", "error al guardar zona: "),
    "st.loadtitle": _e("Load zone", "Charger zone", "Carica zona", "Zone laden", "Cargar zona"),
    "st.zloaderr": _e("zone load error: ", "erreur de chargement zone : ", "errore caricamento zona: ",
                      "Fehler beim Zonenladen: ", "error al cargar zona: "),
    # v7.7.0 fase 2: zoom video
    "vid.open": _e("Open folder", "Ouvrir le dossier", "Apri cartella",
                   "Ordner öffnen", "Abrir carpeta"),
    "vid.title": _e("Zoom video", "Vidéo zoom", "Video zoom", "Zoom-Video", "Vídeo zoom"),
    "vid.frames": _e("Frames:", "Images :", "Frame:", "Frames:", "Fotogramas:"),
    "vid.fps": _e("FPS:", "IPS :", "FPS:", "FPS:", "FPS:"),
    "vid.prog": _e("Frame {0}/{1}...", "Image {0}/{1}...", "Frame {0}/{1}...",
                 "Frame {0}/{1}...", "Fotograma {0}/{1}..."),
    "vid.done": _e("video saved: ", "vidéo enregistrée : ", "video salvato: ",
                 "Video gespeichert: ", "vídeo guardado: "),
    "vid.kept": _e("PNG sequence kept: ", "séquence PNG conservée : ",
                 "sequenza PNG mantenuta: ", "PNG-Sequenz behalten: ",
                 "secuencia PNG conservada: "),
    "st.favoutside": _e("Favorite must stay inside the zone folder. ",
                        "Le favori doit rester dans le dossier zone. ",
                        "Il favorito deve restare nella cartella zone. ",
                        "Der Favorit muss im Zone-Ordner bleiben. ",
                        "La favorita debe permanecer en la carpeta zone. "),
    "st.favdelerr": _e("delete favorite failed: ", "échec suppression favori : ",
                       "eliminazione favorito fallita: ",
                       "Favorit konnte nicht gelöscht werden: ",
                       "error al eliminar favorita: "),
    "st.alreadyfull": _e("Already at the full set: frame a zone first.",
                         "Déjà sur l'ensemble complet : cadrez d'abord une zone.",
                         "Già sull'insieme intero: inquadra prima una zona.",
                         "Bereits auf der Gesamtmenge: erst eine Zone wählen.",
                         "Ya en el conjunto completo: encuadre primero una zona."),
    "st.backprog": _e("Back to set {0}/{1}... (Esc to stop)",
                      "Retour à l'ensemble {0}/{1}... (Échap pour arrêter)",
                      "Torna all'insieme {0}/{1}... (Esc per fermare)",
                      "Zurück zur Menge {0}/{1}... (Esc zum Abbrechen)",
                      "Volver al conjunto {0}/{1}... (Esc para detener)"),
    # instructions dialog
    "h.title": _e("Instructions", "Instructions", "Istruzioni", "Anleitung", "Instrucciones"),
    "h.head": _e("Mandelbrot Set — instructions", "Ensemble de Mandelbrot — instructions",
                 "Insieme di Mandelbrot — istruzioni", "Mandelbrot-Menge — Anleitung",
                 "Conjunto de Mandelbrot — instrucciones"),
    "h.body": _e(
        "Navigation: wheel to zoom at cursor (x0.7 / x1.43), click for 2x zoom at cursor, "
        "right click (two fingers on trackpad) for 0.5x zoom at cursor, drag to pan, "
        "+ / - keys to step iterations by 50 (except while typing), r to reset.\n\n"
        "Engine and precision: Engine toolbar (CPU / CUDA / Metal / Vulkan) and Precision "
        "(32 / 64); unavailable backends stay grey. With multiple GPUs, the GPU dropdown "
        "chooses the engine device/adapter, or Both to split rendering over 2 CUDA cards "
        "(auto-calibrated ratio; the benchmark stays on the selected single). CUDA needs "
        "NVIDIA driver + runtime; Vulkan works out-of-the-box.\n\n"
        "Iterations: Auto computes mi from zoom; manual sets the value (Enter) or changes "
        "it by ±50.\n\n"
        "Palette, files, photo and benchmark: palette from registry (default Fire); File menu "
        "to save PNG (Ctrl+S) and JSON zones; Recalculate + 1x1 scale (default, current view) / "
        "2x2 / 4x4 / 8x8: the selection recalculates immediately and stays active; NxN "
        "recalculates at N times per side with antialiasing. Benchmark runs the standardized "
        "8 s test (Standard), or 3 x 8 s runs keeping the best (Expert).",
        "Navigation : molette pour zoomer au curseur (x0.7 / x1.43), clic pour zoom x2 au curseur, "
        "clic droit (deux doigts) pour zoom x0.5, glisser pour déplacer, touches + / - pour "
        "changer les itérations par 50 (sauf en saisie), r pour réinitialiser.\n\n"
        "Moteur et précision : barre Moteur (CPU / CUDA / Metal / Vulkan) et Précision (32 / 64) ; "
        "les backends indisponibles restent grisés. Avec plusieurs GPU, le menu GPU choisit "
        "l'appareil, ou Les deux pour partager le rendu sur 2 cartes CUDA (ratio auto-calibré ; "
        "le benchmark reste sur la carte choisie). CUDA exige pilote NVIDIA + runtime ; Vulkan "
        "fonctionne directement.\n\n"
        "Itérations : Auto calcule mi depuis le zoom ; en manuel, valeur (Entrée) ou ±50.\n\n"
        "Palette, fichiers, photo et benchmark : palette du registre (défaut Fire) ; menu Fichier "
        "pour PNG (Ctrl+S) et zones JSON ; Recalculer + échelle 1x1 (défaut) / 2x2 / 4x4 / 8x8. "
        "Benchmark : test standardisé de 8 s (Standard), ou 3 x 8 s en gardant le meilleur (Expert).",
        "Navigazione: rotella per zoomare al cursore (x0.7 / x1.43), "
        "click per zoom x2 al cursore, click destro (due dita sul trackpad) "
        "per zoom x0.5 al cursore, trascinamento per spostare la vista, "
        "tasti + / - per variare le iterazioni di 50 "
        "(tranne mentre si scrive), r per il reset.\n\n"
        "Motore e precisione: toolbar Motore (CPU / CUDA / Metal / Vulkan) "
        "e Precisione (32 / 64); i backend non disponibili restano grigi. "
        "Con piu' GPU, il dropdown GPU sceglie device/adapter del motore, "
        "o Entrambe per spartire il render sulle 2 CUDA (rapporto "
        "auto-calibrato; il benchmark resta sulla singola selezionata). "
        "CUDA richiede driver NVIDIA + runtime; Vulkan funziona out-of-the-box.\n\n"
        "Iterazioni: Auto calcola mi dallo zoom; in manuale si imposta il "
        "valore (Invio) o lo si cambia di ±50.\n\n"
        "Palette, file, foto e benchmark: palette dal registro (default fuoco); "
        "menu File per salvare PNG (Ctrl+S) e zone JSON; Ricalcola + scala "
        "1x1 (default, vista corrente) / 2x2 / 4x4 / 8x8: la selezione "
        "ricalcola subito e resta attiva; NxN ricalcola a N volte per lato con "
        "antialiasing. Benchmark esegue "
        "il test standardizzato di 8 s (Standard), "
        "oppure 3 prove da 8 s di cui vale la migliore (Esperta).",
        "Navigation: Rad zum Zoomen am Cursor (x0.7 / x1.43), Klick für 2x-Zoom am Cursor, "
        "Rechtsklick (zwei Finger) für 0.5x-Zoom, Ziehen zum Schwenken, Tasten + / - für "
        "Iterationen ±50 (außer bei Eingabe), r zum Zurücksetzen.\n\n"
        "Engine und Präzision: Engine-Leiste (CPU / CUDA / Metal / Vulkan) und Präzision "
        "(32 / 64); unverfügbare Backends bleiben grau. Bei mehreren GPUs wählt das GPU-Menü "
        "das Gerät, oder Beide für Split-Rendering auf 2 CUDA-Karten (auto-kalibriertes "
        "Verhältnis; der Benchmark bleibt auf der gewählten Karte). CUDA braucht NVIDIA-Treiber "
        "+ Runtime; Vulkan funktioniert direkt.\n\n"
        "Iterationen: Auto berechnet mi aus dem Zoom; manuell per Wert (Enter) oder ±50.\n\n"
        "Palette, Dateien, Foto und Benchmark: Palette aus Registry (Standard Fire); Menü Datei "
        "für PNG (Strg+S) und JSON-Zonen; Neu berechnen + 1x1 (Standard) / 2x2 / 4x4 / 8x8. "
        "Benchmark: standardisierter 8-s-Test (Standard) oder 3 x 8 s mit Bestwert (Experte).",
        "Navegación: rueda para zoom en el cursor (x0.7 / x1.43), clic para zoom 2x en el cursor, "
        "clic derecho (dos dedos) para zoom 0.5x, arrastrar para desplazar, teclas + / - para "
        "cambiar las iteraciones en 50 (salvo escribiendo), r para restablecer.\n\n"
        "Motor y precisión: barra Motor (CPU / CUDA / Metal / Vulkan) y Precisión (32 / 64); "
        "los backends no disponibles quedan grises. Con varias GPU, el menú GPU elige el "
        "dispositivo, o Ambas para repartir el render en 2 CUDA (proporción auto-calibrada; "
        "la prueba queda en la seleccionada). CUDA exige driver NVIDIA + runtime; Vulkan "
        "funciona directamente.\n\n"
        "Iteraciones: Auto calcula mi desde el zoom; manual con valor (Enter) o ±50.\n\n"
        "Paleta, archivos, foto y prueba: paleta del registro (defecto Fire); menú Archivo para "
        "PNG (Ctrl+S) y zonas JSON; Recalcular + escala 1x1 (defecto) / 2x2 / 4x4 / 8x8. "
        "Prueba: test estandarizado de 8 s (Estándar) o 3 x 8 s quedándose con la mejor (Experta)."),
    # recent dialog
    "r.title": _e("Recent changes", "Nouveautés", "Novità recenti", "Neuigkeiten", "Novedades"),
    "r.head": _e("Latest changes", "Derniers changements", "Ultime modifiche", "Letzte Änderungen", "Últimos cambios"),
    # about dialog
    "a.title": _e("About", "À propos", "Informazioni", "Über", "Acerca de"),
    "a.head": _e("Mandelbrot Set", "Ensemble de Mandelbrot", "Insieme di Mandelbrot",
                 "Mandelbrot-Menge", "Conjunto de Mandelbrot"),
    "a.version": _e("Version {0}", "Version {0}", "Versione {0}", "Version {0}", "Versión {0}"),
    "a.author": _e("Author: Francesco Ferrara", "Auteur : Francesco Ferrara", "Autore: Francesco Ferrara",
                   "Autor: Francesco Ferrara", "Autor: Francesco Ferrara"),
    # verify dialog
    "v.title": _e("Verify benchmark", "Vérifier benchmark", "Verifica benchmark",
                  "Benchmark prüfen", "Verificar prueba"),
    "v.head": _e("Verify authenticity code", "Vérifier le code d'authenticité", "Verifica codice di autenticità",
                 "Authentizitätscode prüfen", "Verificar código de autenticidad"),
    "v.prompt": _e("Type the code and data read from the screenshot:",
                   "Saisissez le code et les données lus sur la capture :",
                   "Digita codice e dati letti dallo screenshot:",
                   "Code und Daten aus dem Screenshot eingeben:",
                   "Digite el código y los datos leídos de la captura:"),
    "v.code": _e("Code", "Code", "Codice", "Code", "Código"),
    "v.hw": _e("Hardware", "Matériel", "Hardware", "Hardware", "Hardware"),
    "v.engine": _e("Engine", "Moteur", "Motore", "Engine", "Motor"),
    "v.prec": _e("Precision", "Précision", "Precisione", "Präzision", "Precisión"),
    "v.ver": _e("Version", "Version", "Versione", "Version", "Versión"),
    "v.iter": _e("Iterations", "Itérations", "Iterazioni", "Iterationen", "Iteraciones"),
    "v.secs": _e("Seconds", "Secondes", "Secondi", "Sekunden", "Segundos"),
    "v.ok": _e("OK", "OK", "OK", "OK", "OK"),
    "v.hwdiv": _e("DIFFERENT HW", "MATÉRIEL DIFFÉRENT", "HW DIVERSO", "ANDERE HW", "HW DISTINTO"),
    "v.tamper": _e("TAMPERED", "FALSIFIÉ", "MANOMESSO", "MANIPULIERT", "MANIPULADO"),
    "v.badfmt": _e("INVALID FORMAT", "FORMAT INVALIDE", "FORMATO INVALIDO", "UNGÜLTIGES FORMAT", "FORMATO INVÁLIDO"),
    "v.verify": _e("Verify", "Vérifier", "Verifica", "Prüfen", "Verificar"),
    "v.copied": _e("copied!", "copié !", "copiato!", "kopiert!", "¡copiado!"),
    "v.copy": _e("Copy", "Copier", "Copia", "Kopieren", "Copiar"),
    # benchmark dialog
    "b.std": _e("Standardized benchmark", "Benchmark standardisé", "Benchmark standardizzato",
                   "Standardisierter Benchmark", "Prueba estandarizada"),
    "b.restitle": _e("Benchmark — result", "Benchmark — résultat", "Benchmark — risultato",
                     "Benchmark — Ergebnis", "Prueba — resultado"),
    "b.reshead": _e("Result", "Résultat", "Risultato", "Ergebnis", "Resultado"),
    "b.equiv": _e("= {0} equivalents ({1} ms each)", "= {0} équivalents ({1} ms chacun)",
                   "= {0} equivalenti ({1} ms ciascuno)", "= {0} Äquivalente (je {1} ms)",
                   "= {0} equivalentes ({1} ms cada uno)"),
    "b.runcount": _e("{0} renderings {1}x in {2} s   ·   ", "{0} rendus {1}x en {2} s   ·   ",
                      "{0} rendering {1}x in {2} s   ·   ", "{0} Renderings {1}x in {2} s   ·   ",
                      "{0} renderizados {1}x en {2} s   ·   "),
    "b.rendercount": _e("{0} renderings in {1} s   ·   {2} ms each",
                        "{0} rendus en {1} s   ·   {2} ms chacun",
                        "{0} rendering in {1} s   ·   {2} ms ciascuno",
                        "{0} Renderings in {1} s   ·   {2} ms pro Stück",
                        "{0} renderizados en {1} s   ·   {2} ms cada uno"),
    "b.title": _e("Mandelbrot Benchmark", "Benchmark Mandelbrot", "Benchmark Mandelbrot",
                  "Mandelbrot-Benchmark", "Prueba Mandelbrot"),
    "b.params": _e("Test parameters (region and duration comparable across versions):",
                   "Paramètres du test (région et durée comparables entre versions) :",
                   "Parametri del test (regione e durata comparabili tra versioni):",
                   "Testparameter (Region und Dauer über Versionen vergleichbar):",
                   "Parámetros de la prueba (región y duración comparables entre versiones):"),
    "b.modeStd": _e("Standard: 1 run of 8 s", "Standard : 1 essai de 8 s", "Standard: 1 prova da 8 s",
                    "Standard: 1 Lauf à 8 s", "Estándar: 1 pasada de 8 s"),
    "b.modeExp": _e("Expert: 3 runs of 8 s, best wins", "Expert : 3 essais de 8 s, le meilleur gagne",
                    "Esperta: 3 prove da 8 s, vale la migliore", "Experte: 3 Läufe à 8 s, Bestwert zählt",
                    "Experta: 3 pasadas de 8 s, vale la mejor"),
    "b.cancel": _e("Cancel", "Annuler", "Annulla", "Abbrechen", "Cancelar"),
    "b.go": _e("Start", "Démarrer", "Avvia", "Start", "Iniciar"),
    "b.apply": _e("Apply", "Appliquer", "Applica", "Übernehmen", "Aplicar"),
    "b.result": _e("Result", "Résultat", "Risultato", "Ergebnis", "Resultado"),
    "b.rps": _e("renderings / second", "rendus / seconde", "rendering / secondo",
                "Renderings / Sekunde", "renderizados / segundo"),
    "b.bestof": _e("best of 3 runs of 8 s", "meilleur de 3 essais de 8 s", "migliore di 3 prove da 8 s",
                   "bester von 3 Läufen à 8 s", "mejor de 3 pasadas de 8 s"),
    "b.auth": _e("Authenticity code:", "Code d'authenticité :", "Codice di autenticità:",
                 "Authentizitätscode:", "Código de autenticidad:"),
    "b.csv": _e("Export CSV", "Exporter CSV", "Esporta CSV",
                "CSV exportieren", "Exportar CSV"),
    "b.compare": _e("Comparison with historical references (renderings/s):",
                    "Comparaison aux références (rendus/s) :",
                    "Confronto coi riferimenti storici (rendering/s):",
                    "Vergleich mit Referenzwerten (Renderings/s):",
                    "Comparación con referencias históricas (renderizados/s):"),
    "b.thisrun": _e("this run", "cette session", "questa run",
                    "diese Messung", "esta prueba"),
    "b.renderlimit": _e("Single rendering over %d s (GPU/CPU hung?)",
                        "Rendu unique > %d s (GPU/CPU bloqué ?)",
                        "Rendering singolo oltre %d s (GPU/CPU bloccata?)",
                        "Einzelrender über %d s (GPU/CPU hängt?)",
                        "Renderizado único > %d s (¿GPU/CPU bloqueada?)"),
    "b.norender": _e("No rendering completed", "Aucun rendu terminé",
                     "Nessun rendering completato", "Kein Rendering abgeschlossen",
                     "Ningún renderizado completado"),
    "b.failed": _e("BENCHMARK FAILED", "BENCHMARK ÉCHOUÉ", "BENCHMARK FALLITO",
                   "BENCHMARK FEHLGESCHLAGEN", "PRUEBA FALLIDA"),
    "b.cudabusy": _e("CUDA device busy or resetting: retry shortly or restart the app before relaunching.",
                     "Appareil CUDA occupé ou en reset : réessayez ou redémarrez l'app.",
                     "Device CUDA occupato o in reset: riprova tra poco o riavvia l'app prima di rilanciare.",
                     "CUDA-Gerät beschäftigt oder setzt zurück: gleich erneut versuchen oder App neu starten.",
                     "Dispositivo CUDA ocupado o reiniciando: reintente o reinicie la app."),
    "b.testparams": _e("Test parameters:", "Paramètres du test :", "Parametri del test:",
                       "Testparameter:", "Parámetros de la prueba:"),
    # benchmark table rows
    "r.region": _e("Region", "Région", "Regione", "Region", "Región"),
    "r.half": _e("Half side", "Demi-côté", "Metà lato", "Halbe Seite", "Medio lado"),
    "r.iter": _e("Iterations", "Itérations", "Iterazioni", "Iterationen", "Iteraciones"),
    "r.auto": _e(" (auto formula)", " (formule auto)", " (formula auto)", " (Auto-Formel)", " (fórmula auto)"),
    "r.res": _e("Resolution", "Résolution", "Risoluzione", "Auflösung", "Resolución"),
    "r.perside": _e(" per side", " par côté", " per lato", " pro Seite", " por lado"),
    "r.method": _e("Method", "Méthode", "Metodo", "Methode", "Método"),
    "r.gpu4x": _e("GPU: 4x area dilution, rps ×4", "GPU : dilution 4x, rps ×4",
                  "GPU: diluizione 4x area, rps ×4", "GPU: 4x-Flächenverdünnung, rps ×4",
                  "GPU: dilución 4x de área, rps ×4"),
    "r.cpu1x": _e("CPU: 1x (no dilution)", "CPU : 1x (sans dilution)", "CPU: 1x (no diluizione)",
                  "CPU: 1x (keine Verdünnung)", "CPU: 1x (sin dilución)"),
    "r.engine": _e("Engine", "Moteur", "Motore", "Engine", "Motor"),
    "r.current": _e("(current)", "(actuel)", "(corrente)", "(aktuell)", "(actual)"),
    "r.hw": _e("Hardware", "Matériel", "Hardware", "Hardware", "Hardware"),
    "r.dur": _e("Duration", "Durée", "Durata", "Dauer", "Duración"),
    "r.mode": _e("Mode", "Mode", "Modalità", "Modus", "Modalidad"),
    "r.expv": _e("Expert: 3 × 8 s, best wins", "Expert : 3 × 8 s, le meilleur gagne",
                 "Esperta: 3 × 8 s, vale la migliore", "Experte: 3 × 8 s, Bestwert zählt",
                 "Experta: 3 × 8 s, vale la mejor"),
    "r.stdv": _e("Standard: 8 s", "Standard : 8 s", "Standard: 8 s", "Standard: 8 s", "Estándar: 8 s"),
    "r.secs": _e("{0} s", "{0} s", "{0} s", "{0} s", "{0} s"),
    # status: benchmark / photo lifecycle
    "st.brun": _e("benchmark running", "benchmark en cours", "benchmark in corso",
                 "Benchmark läuft", "prueba en curso"),
    "st.bexp": _e("expert benchmark running (run {0}/{1})...", "benchmark expert en cours (essai {0}/{1})...",
                  "benchmark esperto in corso (prova {0}/{1})...",
                  "Experten-Benchmark läuft (Lauf {0}/{1})...",
                  "prueba experta en curso (pasada {0}/{1})..."),
    "st.bdone": _e("benchmark complete", "benchmark terminé", "benchmark completato",
                   "Benchmark abgeschlossen", "prueba completada"),
    "st.bbusy": _e("benchmark already running", "benchmark déjà en cours", "benchmark gia' in corso",
                   "Benchmark läuft bereits", "prueba ya en curso"),
    "st.bcancel": _e("benchmark cancelled", "benchmark annulé", "benchmark annullato",
                     "Benchmark abgebrochen", "prueba cancelada"),
    "st.bphoto": _e("recalc running: benchmark starts when ready...",
                   "recalcul en cours : le benchmark démarre dès prêt...",
                   "ricalcolo in corso: il benchmark parte appena pronto...",
                   "Neuberechnung läuft: Benchmark startet bei Bereitschaft...",
                   "recalculando: la prueba empezará cuando esté listo..."),
    "st.bphotoff": _e("benchmark running (recalc suspended)", "benchmark en cours (recalcul suspendu)",
                      "benchmark in corso (ricalcolo sospeso)", "Benchmark läuft (Neuberechnung pausiert)",
                      "prueba en curso (recálculo suspendido)"),
    "st.photoq": _e("recalc queued (starts when ready)...", "recalcul en file (démarre dès prêt)...",
                    "ricalcolo accodato (parte appena pronto)...", "Neuberechnung warteschlangiert...",
                    "recálculo en cola (empieza cuando esté listo)..."),
    "st.photofail": _e("recalc failed: ", "échec du recalcul : ", "ricalcolo fallito: ",
                       "Neuberechnung fehlgeschlagen: ", "falló el recálculo: "),
    "st.photostale": _e("recalc discarded (view changed)", "recalcul écarté (vue changée)",
                        "ricalcolo scartato (vista cambiata)", "Neuberechnung verworfen (Ansicht geändert)",
                        "recálculo descartado (vista cambiada)"),
    "st.photobusy": _e("recalculating antialiasing {0}x{0}, do not touch...",
                       "recalcul antialiasing {0}x{0}, ne touchez pas...",
                       "ricalcolo in corso antialiasing {0}x{0}, non toccare...",
                       "Antialiasing {0}x{0} wird neu berechnet, nicht anfassen...",
                       "recalculando antialiasing {0}x{0}, no tocar..."),
    # view request reasons (status)
    "q.lang": _e("language changed", "langue modifiée", "lingua cambiata",
                 "Sprache geändert", "idioma cambiado"),
    "q.config": _e("config loaded", "config chargée", "config caricata", "Konfig geladen", "config cargada"),
    "q.init": _e("initial", "initiale", "iniziale", "initial", "inicial"),
    "q.zoom": _e("zoom", "zoom", "zoom", "Zoom", "zoom"),
    "q.pan": _e("pan", "déplacement", "pan", "Schwenken", "desplazar"),
    "q.resize": _e("resized", "redimensionnée", "ridimensionata", "Größe geändert", "redimensionada"),
    "q.miauto": _e("MI: auto", "MI : auto", "MI: auto", "MI: auto", "MI: auto"),
    "q.mifix": _e("MI: fixed", "MI : fixes", "MI: fissi", "MI: fest", "MI: fijas"),
    "q.michg": _e("iterations changed", "itérations modifiées", "iterazioni modificate",
                  "Iterationen geändert", "iteraciones cambiadas"),
    "q.engine": _e("engine: {0}", "moteur : {0}", "motore: {0}", "Engine: {0}", "motor: {0}"),
    "q.prec": _e("precision: {0}", "précision : {0}", "precisione: {0}", "Präzision: {0}", "precisión: {0}"),
    "q.reset": _e("full reset", "reset total", "reset totale", "vollständiger Reset",
                  "restablecimiento total"),
    "q.pal": _e("palette: {0}", "palette : {0}", "palette: {0}", "Palette: {0}", "paleta: {0}"),
    "q.gpu": _e("gpu: {0}", "gpu : {0}", "gpu: {0}", "GPU: {0}", "gpu: {0}"),
    "q.split": _e("split recalibrated", "split recalibré", "split ricalibrato",
                  "Split neu kalibriert", "split recalibrado"),
    "q.manual": _e("manual recalc", "recalcul manuel", "ricalcolo manuale", "manuelle Neuberechnung",
                   "recálculo manual"),
    "q.aaphoto": _e("antialiasing recalc {0}x{0}", "recalcul antialiasing {0}x{0}",
                    "ricalcolo antialiasing {0}x{0}", "Antialiasing-Neuberechnung {0}x{0}",
                    "recálculo antialiasing {0}x{0}"),
    # v7.7.0 fase 2: history / Julia / back-to-set reasons
    "q.back": _e("back", "retour", "indietro", "zurück", "atrás"),
    "q.fwd": _e("forward", "avant", "avanti", "vor", "adelante"),
    "q.julia": _e("julia mode", "mode Julia", "modalità Julia", "Julia-Modus", "modo Julia"),
    "q.juliaset": _e("julia c set", "c Julia fixé", "c Julia fissata", "Julia-c gesetzt", "c Julia fijada"),
    "q.backdone": _e("back to set done", "retour à l'ensemble terminé",
                     "torna all'insieme completato", "Zurück zur Menge fertig",
                     "volver al conjunto terminado"),
    "q.backframe": _e("back to set", "retour à l'ensemble", "torna all'insieme",
                      "zurück zur Menge", "volver al conjunto"),
    "q.backcancel": _e("back to set cancelled", "retour à l'ensemble annulé",
                       "torna all'insieme annullato", "zurück zur Menge abgebrochen",
                       "volver al conjunto cancelado"),
    # file dialogs
    "ft.png": _e("PNG images", "Images PNG", "Immagini PNG", "PNG-Bilder", "Imágenes PNG"),
    "ft.json": _e("JSON files", "Fichiers JSON", "File JSON", "JSON-Dateien", "Archivos JSON"),
    "ft.all": _e("All files", "Tous fichiers", "Tutti i file", "Alle Dateien", "Todos los archivos"),
    # palette display names
    "pal.fuoco": _e("Fire", "Feu", "Fuoco", "Feuer", "Fuego"),
    "pal.ghiaccio": _e("Ice", "Glace", "Ghiaccio", "Eis", "Hielo"),
    "pal.termal": _e("Thermal", "Thermique", "Termal", "Thermal", "Térmico"),
    "pal.ocean": _e("Ocean", "Océan", "Ocean", "Ozean", "Océano"),
    "pal.violet": _e("Violet", "Violet", "Violet", "Violett", "Violeta"),
    "pal.desert": _e("Desert", "Désert", "Deserto", "Wüste", "Desierto"),
    "pal.forest": _e("Forest", "Forêt", "Foresta", "Wald", "Bosque"),
    # status bar tokens
    "s.aspect": _e("Window resized to screen aspect.",
                   "Fenêtre redimensionnée au format de l'écran.",
                   "Finestra ridimensionata allo schermo.",
                   "Fenster auf Bildschirmformat angepasst.",
                   "Ventana ajustada a la pantalla."),
    "st.palette": _e("palette", "palette", "palette", "Palette", "paleta"),
    "st.render": _e("render", "rendu", "render", "Rendern", "render"),
    "st.single": _e(" · single-core: reason in {0} > {1}", " · single-core : motif dans {0} > {1}",
                    " · single-core: motivo in {0} > {1}", " · Single-Core: Grund in {0} > {1}",
                    " · single-core: motivo en {0} > {1}"),
    # verify details (expert.py)
    "x.emptyhw": _e("empty hardware name", "nom de matériel vide", "nome hardware vuoto",
                    "leerer Hardware-Name", "nombre de hardware vacío"),
    "x.badfp": _e("fingerprint {0}, in code {1}: mistyped name or screenshot from another machine",
                  "empreinte {0}, dans le code {1} : nom mal saisi ou capture d'une autre machine",
                  "impronta {0}, nel codice {1}: nome digitato male o screenshot di un'altra macchina",
                  "Fingerprint {0}, im Code {1}: Name falsch getippt oder Screenshot von anderer Maschine",
                  "huella {0}, en el código {1}: nombre mal escrito o captura de otra máquina"),
    "x.badchk": _e("checksum {0}, in code {1}: at least one field (rps, engine, version, mi, secs) mismatch",
                   "checksum {0}, dans le code {1} : au moins un champ (rps, moteur, version, mi, secs) ne correspond pas",
                   "checksum {0}, nel codice {1}: almeno un campo (rps, motore, versione, mi, secs) non corrisponde",
                   "Checksumme {0}, im Code {1}: mindestens ein Feld (rps, Engine, Version, mi, secs) stimmt nicht",
                   "checksum {0}, en el código {1}: al menos un campo (rps, motor, versión, mi, secs) no coincide"),
    "x.okdetail": _e("code consistent with all fields", "code cohérent avec tous les champs",
                     "codice coerente con tutti i campi", "Code stimmt mit allen Feldern überein",
                     "código coherente con todos los campos"),
    # status: split
    "st.splitratio": _e("split ratio: {0}", "ratio du split : {0}", "split ratio: {0}",
                        "Split-Verhältnis: {0}", "relación de split: {0}"),
    "st.splitparity": _e("split disabled: parity failed (diff {0}%{1})",
                         "split désactivé : parité échouée (écart {0}%{1})",
                         "split disabilitato: parity fallita (diff {0}%{1})",
                         "Split deaktiviert: Parität fehlgeschlagen (Diff {0}%{1})",
                         "split desactivado: paridad fallida (dif {0}%{1})"),
    # export image dialog (v7.6.0 parity: wallpaper sizes + progress + cancel)
    "p.title": _e("Export image", "Exporter l'image", "Esporta immagine",
                  "Bild exportieren", "Exportar imagen"),
    "p.size": _e("Size:", "Taille :", "Dimensione:", "Größe:", "Tamaño:"),
    "p.info": _e("{engine} \u00b7 {mode} \u00b7 {palette} \u00b7 iter {iter} \u00b7 {W}x{H} ({mp} MPixel), AA{k}x \u2014 {samples} MPixel of samples.",
                 "{engine} \u00b7 {mode} \u00b7 {palette} \u00b7 iter {iter} \u00b7 {W}x{H} ({mp} Mpixel), AA{k}x \u2014 {samples} Mpixel d'\u00e9chantillons.",
                 "{engine} \u00b7 {mode} \u00b7 {palette} \u00b7 iter {iter} \u00b7 {W}x{H} ({mp} MPixel), AA{k}x \u2014 {samples} MPixel di campioni.",
                 "{engine} \u00b7 {mode} \u00b7 {palette} \u00b7 Iter {iter} \u00b7 {W}x{H} ({mp} MPixel), AA{k}x \u2014 {samples} MPixel an Samples.",
                 "{engine} \u00b7 {mode} \u00b7 {palette} \u00b7 iter {iter} \u00b7 {W}x{H} ({mp} MPixel), AA{k}x \u2014 {samples} MPixel de muestras."),
    "p.aa": _e("Antialiasing:", "Anticrénelage :", "Antialiasing:",
               "Antialiasing:", "Antialiasing:"),
    "p.current": _e("Screen Proportions ({0}x{1})", "Proportions écran ({0}x{1})",
                    "Proporzioni schermo ({0}x{1})", "Bildschirmproportionen ({0}x{1})",
                    "Proporciones pantalla ({0}x{1})"),
    "p.asview": _e("As view", "Comme la vue", "Come vista", "Wie Ansicht", "Como la vista"),
    "p.custom": _e("Custom…", "Personnalisé…", "Personalizzato…", "Benutzerdefiniert…", "Personalizado…"),
    "p.wxh": _e("Width × height:", "Largeur × hauteur :", "Larghezza × altezza:",
                "Breite × Höhe:", "Ancho × alto:"),
    "p.custommsg": _e("Custom dimensions: integers 320…16384 px.",
                      "Dimensions perso : entiers 320…16384 px.",
                      "Dimensioni personalizzate: interi 320…16384 px.",
                      "Eigene Größe: Ganzzahlen 320…16384 px.",
                      "Dimensiones personalizadas: enteros 320…16384 px."),
    "p.busy": _e("Exporting {0}x{1} AA{2}x...", "Exportation {0}x{1} AA{2}x...",
                 "Esportazione {0}x{1} AA{2}x...", "Exportiere {0}x{1} AA{2}x...",
                 "Exportando {0}x{1} AA{2}x..."),
    "p.fail": _e("export failed: ", "échec de l'export : ", "esportazione fallita: ",
                 "Export fehlgeschlagen: ", "falló la exportación: "),
    "p.cancelled": _e("export cancelled", "export annulé", "esportazione annullata",
                      "Export abgebrochen", "exportación cancelada"),
    # file menu benchmark item (v7.6.0 menu parity with windows-c File menu)
    "m.benchmark": _e("Benchmark...", "Benchmark...", "Benchmark...",
                      "Benchmark...", "Benchmark..."),
    # status hint (v7.6.0 SPEC §5.2 parity) + control tooltips (Tk has no
    # native tooltips; menu items cannot carry them — recorded deviation)
    "m.gpuauto": _e("Auto", "Auto", "Auto", "Automatisch", "Auto"),
    "m.hint": _e("Left/Right click: zoom | Wheel: zoom | Drag/arrows: pan | R: reset | S: save",
                 "Clic gauche/droit : zoom | Molette : zoom | Glisser/flèches : déplacer | R : reset | S : sauver",
                 "Click sinistro/destro: zoom | Rotella: zoom | Trascina/frecce: pan | R: reset | S: salva",
                 "Links-/Rechtsklick: Zoom | Rad: Zoom | Ziehen/Pfeile: Schwenken | R: Reset | S: Speichern",
                 "Clic izq/der: zoom | Rueda: zoom | Arrastrar/flechas: desplazar | R: restablecer | S: guardar"),
    "t.cpu": _e("CPU multicore engine (always available)",
                "Moteur CPU multic\u0153ur (toujours disponible)",
                "Motore CPU multicore (sempre disponibile)",
                "CPU-Multicore-Engine (immer verf\u00fcgbar)",
                "Motor CPU multin\u00facleo (siempre disponible)"),
    "t.cuda": _e("CUDA engine: NVIDIA GPU via native kernels (float/double)",
                 "Moteur CUDA : GPU NVIDIA via noyaux natifs (float/double)",
                 "Motore CUDA: GPU NVIDIA via kernel nativi (float/double)",
                 "CUDA-Engine: NVIDIA-GPU \u00fcber native Kernel (Float/Double)",
                 "Motor CUDA: GPU NVIDIA mediante kernels nativos (float/double)"),
    "t.metal": _e("Metal engine: Apple GPU via Metal kernels (float/double via DS emulation)",
                  "Moteur Metal : GPU Apple via noyaux Metal (float/double via \u00e9mulation DS)",
                  "Motore Metal: GPU Apple via kernel Metal (float/double via emulazione DS)",
                  "Metal-Engine: Apple-GPU \u00fcber Metal-Kernel (Float/Double via DS-Emulation)",
                  "Motor Metal: GPU Apple mediante kernels Metal (float/double v\u00eda emulaci\u00f3n DS)"),
    "t.vulkan": _e("Vulkan engine: GPU via wgpu (float)",
                   "Moteur Vulkan : GPU via wgpu (float)",
                   "Motore Vulkan: GPU via wgpu (float)",
                   "Vulkan-Engine: GPU \u00fcber wgpu (Float)",
                   "Motor Vulkan: GPU mediante wgpu (float)"),
    "t.32": _e("32-bit (float): faster, less precise.",
               "32 bits (float) : plus rapide, moins pr\u00e9cis.",
               "32 bit (float): pi\u00f9 veloce, meno precisa.",
               "32 Bit (Float): schneller, ungenauer.",
               "32 bits (float): m\u00e1s r\u00e1pida, menos precisa."),
    "t.64": _e("64-bit (double): more precise, slower.",
               "64 bits (double) : plus pr\u00e9cis, plus lent.",
               "64 bit (double): pi\u00f9 precisa, pi\u00f9 lenta.",
               "64 Bit (Double): genauer, langsamer.",
               "64 bits (double): m\u00e1s precisa, m\u00e1s lenta."),
    "t.home": _e("Back to set with RealTime animation (Ctrl+Shift+R)",
                 "Retour à l'ensemble avec animation temps réel (Ctrl+Maj+R)",
                 "Torna all'insieme con animazione RealTime (Ctrl+Shift+R)",
                 "Zurück zur Menge mit Echtzeit-Animation (Ctrl+Umschalt+R)",
                 "Volver al conjunto con animación en tiempo real (Ctrl+Mayús+R)"),
    "t.reset": _e("Restore the initial set view (R key)",
                  "Restaurer la vue initiale (touche R)",
                  "Ripristina la vista iniziale (tasto R)",
                  "Anfangsansicht wiederherstellen (Taste R)",
                  "Restablecer la vista inicial (tecla R)"),
    "t.bench": _e("Open the standard benchmark (Ctrl+B)",
                  "Ouvrir le benchmark standard (Ctrl+B)",
                  "Apri il benchmark standard (Ctrl+B)",
                  "Standard-Benchmark öffnen (Strg+B)",
                  "Abrir la prueba estándar (Ctrl+B)"),
    "t.palette": _e("Fractal color palette",
                    "Palette de fractales", "Palette frattali",
                    "Fraktal-Palette", "Paleta de fractales"),
    "t.scale": _e("Recalculation scale (NxN = antialiased)",
                  "Échelle de recalcul (NxN = anticrénelé)",
                  "Scala di ricalcolo (NxN = antialiased)",
                  "Neuberechnungsmaßstab (NxN = geglättet)",
                  "Escala de recálculo (NxN = antialiased)"),
    "t.recalc": _e("Recalculate the current view",
                   "Recalculer la vue actuelle", "Ricalcola la vista corrente",
                   "Aktuelle Ansicht neu berechnen", "Recalcular la vista actual"),
    "t.prec": _e("Precision (f32: faster, f64: more precise)",
                 "Précision (f32 : rapide, f64 : précise)",
                 "Precisione (f32: veloce, f64: precisa)",
                 "Präzision (f32: schnell, f64: präzise)",
                 "Precisión (f32: rápida, f64: precisa)"),
    "t.engine": _e("Computing backend (grey = unavailable)",
                   "Moteur de calcul (gris = indisponible)",
                   "Motore di calcolo (grigio = non disponibile)",
                   "Rechen-Backend (grau = nicht verfügbar)",
                   "Motor de cálculo (gris = no disponible)"),
    "t.gpu": _e("Video card to use (Auto = the most powerful)",
                "Carte vidéo à utiliser (Auto = la plus puissante)",
                "Scheda video da usare (Auto = la più potente)",
                "Zu verwendende Grafikkarte (Auto = die leistungsstärkste)",
                "Tarjeta de video a usar (Auto = la más potente)"),
    "t.iter": _e("Maximum iterations per pixel",
                 "Itérations maximales par pixel", "Iterazioni massime per pixel",
                 "Maximale Iterationen pro Pixel", "Iteraciones máximas por píxel"),
    "t.auto": _e("Automatic iterations: grow with zoom level",
                 "Itérations automatiques : augmentent avec le zoom",
                 "Iterazioni automatiche: crescono con lo zoom",
                 "Automatische Iterationen: wachsen mit dem Zoom",
                 "Iteraciones automáticas: crecen con el zoom"),
    #__MORE3__
}


