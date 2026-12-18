using System.Globalization;

namespace MandelbrotViewer;

// EFIGS UI strings (SPEC §5.13). English is the fallback for missing keys.
// Array order per key: en, fr, it, de, es.
internal static class Lang
{
    public static readonly string[] Codes = { "en", "fr", "it", "de", "es" };
    public static readonly string[] Names = { "English", "Français", "Italiano", "Deutsch", "Español" };

    private static string _code = "en";
    public static string Code => _code;

    public static void Set(string code)
    {
        if (code == "auto" || code.Length == 0)
        {
            string sys = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName;
            code = Codes.Contains(sys) ? sys : "en";
        }
        _code = Codes.Contains(code) ? code : "en";
    }

    private static Dictionary<string, string[]>? _table;
    private static Dictionary<string, string[]> Table => _table ??= Build();

    public static string Get(string key)
    {
        if (Table.TryGetValue(key, out var row))
        {
            int i = Array.IndexOf(Codes, _code);
            if (i >= 0 && i < row.Length && row[i].Length > 0) return row[i];
            return row[0];
        }
        return key;
    }

    public static string Plural(string singular, string plural, long n) =>
        string.Format(Get(IsSingular(n) ? singular : plural), n);

    // French uses the singular for 0 too; the other EFIGS languages only for 1.
    private static bool IsSingular(long n) => n == 1 || (_code == "fr" && n == 0);

    private static void Add(Dictionary<string, string[]> t,
        string key, string en, string fr, string it, string de, string es) =>
        t[key] = new[] { en, fr, it, de, es };

    private static Dictionary<string, string[]> Build()
    {
        var t = new Dictionary<string, string[]>();
        // Menus: File
        Add(t, "m.file", "&File", "&Fichier", "&File", "&Datei", "&Archivo");
        Add(t, "m.load", "Load &zone...", "Charger &zone...", "Carica &zona...", "&Zone laden...", "Cargar &zona...");
        Add(t, "m.save", "Save &zone...", "Enregistrer &zone...", "Salva &zona...", "&Zone speichern...", "Guardar &zona...");
        Add(t, "m.image", "Save &image as...", "Enregistrer &image sous...", "Salva &immagine con nome...", "&Bild speichern unter...", "Guardar &imagen como...");
        Add(t, "m.bench", "Bench&mark...", "Bench&mark...", "Bench&mark...", "Bench&mark...", "Bench&mark...");
        Add(t, "m.exit", "E&xit", "&Quitter", "&Esci", "&Beenden", "&Salir");
        // Menus: Edit (SPEC §5.3: between File and View on every platform)
        Add(t, "m.edit", "&Edit", "&Édition", "&Modifica", "&Bearbeiten", "&Editar");
        Add(t, "m.undo", "Undo", "Annuler", "Annulla", "Rückgängig", "Deshacer");
        Add(t, "m.redo", "Redo", "Rétablir", "Ripeti", "Wiederholen", "Rehacer");
        Add(t, "m.cut", "Cut", "Couper", "Taglia", "Ausschneiden", "Cortar");
        Add(t, "m.copy", "Copy", "Copier", "Copia", "Kopieren", "Copiar");
        Add(t, "m.paste", "Paste", "Coller", "Incolla", "Einfügen", "Pegar");
        Add(t, "m.selall", "Select &All", "Tout &sélectionner", "&Seleziona tutto", "&Alles auswählen", "Seleccionar &todo");
        // Menus: View
        Add(t, "m.view", "&View", "&Affichage", "&Visualizza", "&Ansicht", "&Ver");
        Add(t, "m.back", "Back", "Précédent", "Indietro", "Zurück", "Atrás");
        Add(t, "m.fwd", "Forward", "Suivant", "Avanti", "Weiter", "Adelante");
        Add(t, "m.julia", "&Julia mode", "Mode &Julia", "Modalità &Julia", "&Julia-Modus", "Modo &Julia");
        Add(t, "m.aspect", "Match screen aspect", "Ajuster au format de l'écran", "Adatta alle &proporzioni dello schermo", "An Bildschirmformat an&passen", "Ajustar a la &pantalla");
        Add(t, "m.frame", "&Screenshot frame", "Cadre de capture", "&Frame screenshot", "Screenshot-Rahmen", "Marco de captura");
        Add(t, "m.frameoff", "Off", "Désactivé", "Disattivato", "Aus", "Desactivado");
        Add(t, "m.addfav", "Save favorite zone…", "Enregistrer zone favorite…", "Salva zona preferita…", "Favoritenzone speichern…", "Guardar zona favorita…");
        Add(t, "m.favs", "Favorite zones", "Zones favorites", "Zone preferite", "Favoritenzonen", "Zonas favoritas");
        Add(t, "m.delfav", "Delete favorite", "Supprimer favori", "Elimina preferito", "Favorit löschen", "Eliminar favorita");
        Add(t, "m.none", "(none)", "(aucun)", "(nessuna)", "(keine)", "(ninguna)");
        Add(t, "m.lang", "&Language", "&Langue", "&Lingua", "&Sprache", "&Idioma");
        Add(t, "m.langsys", "System default", "Système (défaut)", "Sistema (predefinito)", "System (Standard)", "Sistema (predeterminado)");
        // Menus: Generate
        Add(t, "m.gen", "&Generate", "&Générer", "&Genera", "&Erzeugen", "&Generar");
        Add(t, "m.shot", "&Screenshot...", "&Capture d'écran...", "&Istantanea...", "&Screenshot...", "&Captura de pantalla...");
        Add(t, "m.video", "&Zoom video...", "&Vidéo du zoom...", "&Video zoom...", "&Zoomvideo...", "&Video del zoom...");
        Add(t, "m.backset", "Back to set (&RealTime)", "Retour à l'ensemble (&RealTime)", "Torna all'insieme (&RealTime)", "Zurück zur Menge (&RealTime)", "Volver al conjunto (&RealTime)");
        Add(t, "m.stop", "Stop (Esc)", "Arrêter (Échap)", "Interrompi (Esc)", "Stopp (Esc)", "Detener (Esc)");
        // Menus: Help
        Add(t, "m.help", "&Help", "&Aide", "&Aiuto", "&Hilfe", "&Ayuda");
        Add(t, "m.about", "&About...", "À &propos...", "&Informazioni...", "&Über...", "&Acerca de...");
        Add(t, "m.log", "Show &log / diagnostics...", "Afficher &journal / diagnostics...", "Mostra &registro / diagnostica...", "&Protokoll / Diagnose anzeigen...", "Mostrar &registro / diagnóstico...");
        // Toolbar
        Add(t, "t.home", "↩ Home", "↩ Accueil", "↩ Home", "↩ Start", "↩ Inicio");
        Add(t, "t.reset", "Reset", "Réinitialiser", "Reimposta", "Zurücksetzen", "Restablecer");
        Add(t, "t.bench", "Benchmark", "Benchmark", "Benchmark", "Benchmark", "Benchmark");
        Add(t, "t.iter", "Iterations:", "Itérations :", "Iterazioni:", "Iterationen:", "Iteraciones:");
        Add(t, "t.auto", "Auto", "Auto", "Auto", "Auto", "Auto");
        Add(t, "t.pal", "Palette:", "Palette :", "Tavolozza:", "Palette:", "Paleta:");
        Add(t, "t.aa", "AA:", "AA :", "AA:", "AA:", "AA:");
        Add(t, "t.eng", "Engine:", "Moteur :", "Motore:", "Engine:", "Motor:");
        Add(t, "t.cpu", "CPU", "CPU", "CPU", "CPU", "CPU");
        Add(t, "t.cuda", "CUDA", "CUDA", "CUDA", "CUDA", "CUDA");
        Add(t, "t.dx", "DirectX", "DirectX", "DirectX", "DirectX", "DirectX");
        Add(t, "t.prec", "Precision:", "Précision :", "Precisione:", "Präzision:", "Precisión:");
        Add(t, "t.b32", "32", "32", "32", "32", "32");
        Add(t, "t.b64", "64", "64", "64", "64", "64");
        Add(t, "t.gpu", "GPU:", "GPU :", "GPU:", "GPU:", "GPU:");
        Add(t, "t.autodev", "Auto", "Auto", "Auto", "Auto", "Auto");
        // Status bar
        Add(t, "s.ready", "Ready", "Prêt", "Pronto", "Bereit", "Listo");
        Add(t, "s.hint", "Left/Right click: zoom | Wheel: zoom | Drag/arrows: pan | R: reset | S: save",
            "Clic gauche/droit : zoom | Molette : zoom | Glisser/flèches : déplacer | R : réinitialiser | S : enregistrer",
            "Click sinistro/destro: zoom | Rotella: zoom | Trascina/frecce: panoramica | R: reimposta | S: salva",
            "Links-/Rechtsklick: Zoom | Rad: Zoom | Ziehen/Pfeile: Schwenken | R: Zurücksetzen | S: Speichern",
            "Clic izq./der.: zoom | Rueda: zoom | Arrastrar/flechas: desplazar | R: restablecer | S: guardar");
        Add(t, "s.comp", "Computing {0}x{1}, iter={2}...", "Calcul {0}x{1}, itér.={2}...", "Calcolo {0}x{1}, iter.={2}...", "Berechne {0}x{1}, Iter.={2}...", "Calculando {0}x{1}, iter.={2}...");
        Add(t, "s.compPrev", "Computing preview {0}x{1}, iter={2}...", "Calcul aperçu {0}x{1}, itér.={2}...", "Calcolo anteprima {0}x{1}, iter.={2}...", "Berechne Vorschau {0}x{1}, Iter.={2}...", "Calculando vista previa {0}x{1}, iter.={2}...");
        Add(t, "s.center", "Center", "Centre", "Centro", "Mitte", "Centro");
        Add(t, "s.width", "width", "largeur", "larghezza", "Breite", "ancho");
        Add(t, "s.iter", "iter", "itér.", "iter.", "Iter.", "iter.");
        Add(t, "s.auto", " (auto)", " (auto)", " (auto)", " (auto)", " (auto)");
        Add(t, "s.engine", "engine", "moteur", "motore", "Engine", "motor");
        Add(t, "s.prev", " (preview)", " (aperçu)", " (anteprima)", " (Vorschau)", " (vista previa)");
        Add(t, "s.julia", " | Julia c=", " | Julia c=", " | Julia c=", " | Julia c=", " | Julia c=");
        Add(t, "s.beyond", " [beyond float!]", " [au-delà de float !]", " [oltre float!]", " [jenseits von float!]", " [¡más allá de float!]");
        Add(t, "s.zsaved", "Zone saved to {0}", "Zone enregistrée dans {0}", "Zona salvata in {0}", "Zone gespeichert in {0}", "Zona guardada en {0}");
        Add(t, "s.zloaded", "Zone loaded from {0}", "Zone chargée depuis {0}", "Zona caricata da {0}", "Zone geladen aus {0}", "Zona cargada desde {0}");
        Add(t, "s.favsaved", "Favorite saved: {0}", "Favori enregistré : {0}", "Preferito salvato: {0}", "Favorit gespeichert: {0}", "Favorita guardada: {0}");
        Add(t, "s.favopen", "Favorite: {0}", "Favori : {0}", "Preferito: {0}", "Favorit: {0}", "Favorita: {0}");
        Add(t, "s.favdel", "Favorite deleted: {0}", "Favori supprimé : {0}", "Preferito eliminato: {0}", "Favorit gelöscht: {0}", "Favorita eliminada: {0}");
        Add(t, "s.savedto", "Saved to {0}", "Enregistré dans {0}", "Salvato in {0}", "Gespeichert in {0}", "Guardado en {0}");
        Add(t, "s.cancelled", "Cancelled.", "Annulé.", "Annullato.", "Abgebrochen.", "Cancelado.");
        Add(t, "s.backprog", "Back to set {0}/{1}... (Esc to stop)", "Retour {0}/{1}... (Échap pour arrêter)", "Ritorno {0}/{1}... (Esc per fermare)", "Rückkehr {0}/{1}... (Esc zum Abbrechen)", "Volviendo {0}/{1}... (Esc para detener)");
        Add(t, "s.backstart", "Going back to set (AA 1x)... (Esc to stop)", "Retour à l'ensemble (AA 1x)... (Échap pour arrêter)", "Torno all'insieme (AA 1x)... (Esc per fermare)", "Kehre zur Menge zurück (AA 1x)... (Esc zum Abbrechen)", "Volviendo al conjunto (AA 1x)... (Esc para detener)");
        Add(t, "s.backdone", "Back to set: completed.", "Retour terminé.", "Ritorno completato.", "Rückkehr abgeschlossen.", "Vuelta completada.");
        Add(t, "s.backint", "Back to set: interrupted.", "Retour interrompu.", "Ritorno interrotto.", "Rückkehr abgebrochen.", "Vuelta interrumpida.");
        Add(t, "s.already", "Already at the full set: frame a zone first.", "Déjà sur l'ensemble complet : cadrez d'abord une zone.", "Già sull'insieme completo: inquadra prima una zona.", "Bereits auf der vollen Menge: erst einen Bereich wählen.", "Ya está en el conjunto completo: encuadre primero una zona.");
        Add(t, "s.switch", " — switching to CPU", " — bascule vers CPU", " — passo a CPU", " — wechsle zu CPU", " — cambiando a CPU");
        Add(t, "s.fallback", " — falling back to CPU", " — repli vers CPU", " — ripiego su CPU", " — Rückfall auf CPU", " — volviendo a CPU");
        // Dialog titles and message boxes
        Add(t, "d.savePng", "Save PNG", "Enregistrer PNG", "Salva PNG", "PNG speichern", "Guardar PNG");
        Add(t, "d.zone", "Zone", "Zone", "Zona", "Zone", "Zona");
        Add(t, "d.fav", "Favorite zone", "Zone favorite", "Zona preferita", "Favoritenzone", "Zona favorita");
        Add(t, "d.backset", "Back to set", "Retour à l'ensemble", "Torna all'insieme", "Zurück zur Menge", "Volver al conjunto");
        Add(t, "d.video", "Zoom video", "Vidéo du zoom", "Video zoom", "Zoomvideo", "Video del zoom");
        Add(t, "d.error", "Error", "Erreur", "Errore", "Fehler", "Error");
        Add(t, "d.about", "About", "À propos", "Informazioni", "Über", "Acerca de");
        Add(t, "d.saveFavTitle", "Save favorite zone", "Enregistrer zone favorite", "Salva zona preferita", "Favoritenzone speichern", "Guardar zona favorita");
        Add(t, "g.zoneerr", "Cannot load zone:\n{0}", "Chargement zone impossible :\n{0}", "Caricamento zona impossibile:\n{0}", "Zone kann nicht geladen werden:\n{0}", "No se puede cargar la zona:\n{0}");
        Add(t, "g.saveerr", "Save failed:\n{0}", "Échec d'enregistrement :\n{0}", "Salvataggio non riuscito:\n{0}", "Speichern fehlgeschlagen:\n{0}", "Error al guardar:\n{0}");
        Add(t, "g.favdir", "Choose a folder inside:\n{0}", "Choisissez un dossier dans :\n{0}", "Scegli una cartella dentro:\n{0}", "Ordner wählen innerhalb:\n{0}", "Elija una carpeta dentro de:\n{0}");
        Add(t, "g.faverr", "Cannot save favorite:\n{0}", "Enregistrement favori impossible :\n{0}", "Salvataggio preferito impossibile:\n{0}", "Favorit kann nicht gespeichert werden:\n{0}", "No se puede guardar la favorita:\n{0}");
        Add(t, "g.favdel", "Cannot delete:\n{0}", "Suppression impossible :\n{0}", "Eliminazione impossibile:\n{0}", "Löschen nicht möglich:\n{0}", "No se puede eliminar:\n{0}");
        // Tooltips
        Add(t, "tt.home", "Back to set with RealTime animation (Ctrl+Shift+R)", "Retour à l'ensemble avec animation RealTime (Ctrl+Shift+R)", "Torna all'insieme con animazione RealTime (Ctrl+Shift+R)", "Zurück zur Menge mit RealTime-Animation (Ctrl+Shift+R)", "Volver al conjunto con animación RealTime (Ctrl+Shift+R)");
        Add(t, "tt.reset", "Restore the initial set view (R key)", "Restaurer la vue initiale (touche R)", "Ripristina la vista iniziale (tasto R)", "Anfangsansicht wiederherstellen (Taste R)", "Restaurar la vista inicial (tecla R)");
        Add(t, "tt.bench", "Open the standard benchmark (Ctrl+B)", "Ouvrir le benchmark standard (Ctrl+B)", "Apri il benchmark standard (Ctrl+B)", "Standard-Benchmark öffnen (Ctrl+B)", "Abrir la prueba estándar (Ctrl+B)");
        Add(t, "tt.iter", "Maximum iterations per pixel (+/- keys)", "Itérations max par pixel (touches +/-)", "Iterazioni massime per pixel (tasti +/-)", "Maximale Iterationen pro Pixel (Tasten +/-)", "Iteraciones máximas por píxel (teclas +/-)");
        Add(t, "tt.auto", "Automatic iterations: grow with zoom level", "Itérations auto : croissent avec le zoom", "Iterazioni automatiche: crescono con lo zoom", "Automatische Iterationen: wachsen mit Zoom", "Iteraciones automáticas: crecen con el zoom");
        Add(t, "tt.pal", "Fractal color palette (Fire, Ice, Thermal, Ocean, Violet, Desert, Forest)", "Palette du fractal (Fire, Ice, Thermal, Ocean, Violet, Desert, Forest)", "Tavolozza del frattale (Fire, Ice, Thermal, Ocean, Violet, Desert, Forest)", "Fraktal-Farbpalette (Fire, Ice, Thermal, Ocean, Violet, Desert, Forest)", "Paleta del fractal (Fire, Ice, Thermal, Ocean, Violet, Desert, Forest)");
        Add(t, "tt.aa", "Antialiasing: 1x disabled, 2x/4x/8x average of nearby pixels", "Anticrénelage : 1x désactivé, 2x/4x/8x moyenne des pixels voisins", "Antialiasing: 1x disattivato, 2x/4x/8x media dei pixel vicini", "Antialiasing: 1x aus, 2x/4x/8x Mittel benachbarter Pixel", "Antialiasing: 1x desactivado, 2x/4x/8x promedia píxeles vecinos");
        Add(t, "tt.gpu", "Video card to use (Auto = the most powerful)", "Carte vidéo à utiliser (Auto = la plus puissante)", "Scheda video da usare (Auto = la più potente)", "Zu verwendende Grafikkarte (Auto = die stärkste)", "Tarjeta de video a usar (Auto = la más potente)");
        Add(t, "tt.p32", "CPU/CUDA precision 32-bit (float): faster, less precise. Ignored with DirectX.", "Précision CPU/CUDA 32 bits (float) : plus rapide, moins précis. Ignoré avec DirectX.", "Precisione CPU/CUDA 32 bit (float): più veloce, meno preciso. Ignorato con DirectX.", "CPU/CUDA-Präzision 32-Bit (float): schneller, ungenauer. Mit DirectX ignoriert.", "Precisión CPU/CUDA 32 bits (float): más rápida, menos precisa. Ignorado con DirectX.");
        Add(t, "tt.p64", "CPU/CUDA precision 64-bit (double): more precise, slower. Ignored with DirectX.", "Précision CPU/CUDA 64 bits (double) : plus précis, plus lent. Ignoré avec DirectX.", "Precisione CPU/CUDA 64 bit (double): più preciso, più lento. Ignorato con DirectX.", "CPU/CUDA-Präzision 64-Bit (double): genauer, langsamer. Mit DirectX ignoriert.", "Precisión CPU/CUDA 64 bits (double): más precisa, más lenta. Ignorado con DirectX.");
        Add(t, "tt.cpu", "CPU multicore engine (always available)", "Moteur CPU multicœur (toujours disponible)", "Motore CPU multicore (sempre disponibile)", "CPU-Multicore-Engine (immer verfügbar)", "Motor CPU multinúcleo (siempre disponible)");
        Add(t, "tt.cuda", "CUDA engine: NVIDIA GPU via native kernels (float/double)", "Moteur CUDA : GPU NVIDIA via kernels natifs (float/double)", "Motore CUDA: GPU NVIDIA con kernel nativi (float/double)", "CUDA-Engine: NVIDIA-GPU mit nativen Kernels (float/double)", "Motor CUDA: GPU NVIDIA con kernels nativos (float/double)");
        Add(t, "tt.dx", "DirectX engine: real-time GPU (float)", "Moteur DirectX : GPU temps réel (float)", "Motore DirectX: GPU tempo reale (float)", "DirectX-Engine: Echtzeit-GPU (float)", "Motor DirectX: GPU en tiempo real (float)");
        Add(t, "tt.fload", "Reload the view saved in a JSON file (Ctrl+O)", "Recharger la vue depuis un fichier JSON (Ctrl+O)", "Ricarica la vista da un file JSON (Ctrl+O)", "Ansicht aus JSON-Datei laden (Ctrl+O)", "Recargar la vista desde un JSON (Ctrl+O)");
        Add(t, "tt.fsave", "Save the current view (center, scale, iterations) to a JSON file (Ctrl+S)", "Enregistrer la vue (centre, échelle, itérations) en JSON (Ctrl+S)", "Salva la vista (centro, scala, iterazioni) in JSON (Ctrl+S)", "Aktuelle Ansicht (Zentrum, Maßstab, Iterationen) als JSON speichern (Ctrl+S)", "Guardar la vista (centro, escala, iteraciones) en JSON (Ctrl+S)");
        Add(t, "tt.fimg", "Save the current image as PNG (Ctrl+Shift+S)", "Enregistrer l'image en PNG (Ctrl+Shift+S)", "Salva l'immagine in PNG (Ctrl+Shift+S)", "Aktuelles Bild als PNG speichern (Ctrl+Shift+S)", "Guardar la imagen en PNG (Ctrl+Shift+S)");
        Add(t, "tt.fbench", "Standard benchmark: 8s at high iterations (Ctrl+B)", "Benchmark standard : 8 s à hautes itérations (Ctrl+B)", "Benchmark standard: 8 s ad alte iterazioni (Ctrl+B)", "Standard-Benchmark: 8 s bei hohen Iterationen (Ctrl+B)", "Prueba estándar: 8 s con altas iteraciones (Ctrl+B)");
        Add(t, "tt.gen", "Generate output from the view: PNG screenshot or MP4 zoom video", "Générer depuis la vue : capture PNG ou vidéo MP4", "Genera dalla vista: schermata PNG o video MP4", "Aus Ansicht erzeugen: PNG-Screenshot oder MP4-Zoomvideo", "Generar desde la vista: captura PNG o video MP4");
        Add(t, "tt.shot", "Screenshot at view resolution with optional AA (Ctrl+Shift+E)", "Capture à la résolution avec AA optionnel (Ctrl+Shift+E)", "Istantanea alla risoluzione con AA opzionale (Ctrl+Shift+E)", "Screenshot in Ansichtsauflösung mit optionalem AA (Ctrl+Shift+E)", "Captura a resolución con AA opcional (Ctrl+Shift+E)");
        Add(t, "tt.vid", "MP4 zoom video with optional AA (Ctrl+Shift+V, requires ffmpeg)", "Vidéo MP4 avec AA optionnel (Ctrl+Shift+V, ffmpeg requis)", "Video MP4 con AA opzionale (Ctrl+Shift+V, richiede ffmpeg)", "MP4-Zoomvideo mit optionalem AA (Ctrl+Shift+V, braucht ffmpeg)", "Video MP4 con AA opcional (Ctrl+Shift+V, requiere ffmpeg)");
        Add(t, "tt.back", "Back to set with RealTime animation (Esc to stop, Ctrl+Shift+R)", "Retour avec animation RealTime (Échap pour arrêter, Ctrl+Shift+R)", "Torna all'insieme con animazione RealTime (Esc per fermare, Ctrl+Shift+R)", "Rückkehr mit RealTime-Animation (Esc zum Stoppen, Ctrl+Shift+R)", "Volver con animación RealTime (Esc para detener, Ctrl+Shift+R)");
        Add(t, "tt.about", "About MandelF (F1)", "À propos de MandelF (F1)", "Informazioni su MandelF (F1)", "Über MandelF (F1)", "Acerca de MandelF (F1)");
        Add(t, "tt.vback", "Go to previous view", "Vue précédente", "Vai alla vista precedente", "Zur vorherigen Ansicht", "Ir a la vista anterior");
        Add(t, "tt.vfwd", "Go to next view", "Vue suivante", "Vai alla vista successiva", "Zur nächsten Ansicht", "Ir a la vista siguiente");
        Add(t, "tt.julia", "Julia set with fixed c (click = sets c, rest unchanged)", "Ensemble Julia à c fixe (clic = définit c)", "Insieme Julia con c fissa (click = imposta c)", "Julia-Menge mit festem c (Klick = setzt c)", "Conjunto Julia con c fija (clic = fija c)");
        Add(t, "tt.aspect", "Resize the window to the screen aspect (WYSIWYG framing for 4K export, Ctrl+T)", "Redimensionner au format de l'écran (cadrage WYSIWYG pour l'export 4K, Ctrl+T)", "Ridimensiona al formato dello schermo (inquadratura WYSIWYG per l'export 4K, Ctrl+T)", "Fenster an Bildschirmformat anpassen (WYSIWYG für 4K-Export, Strg+T)", "Redimensionar al formato de pantalla (encuadre WYSIWYG para exportar en 4K, Ctrl+T)");
        Add(t, "tt.frame", "Show the export frame for a size/orientation in the view (framing guide)", "Afficher le cadre d'export dans la vue (guide de cadrage)", "Mostra il frame di export nella vista (guida di inquadratura)", "Exportrahmen in der Ansicht anzeigen (Ausrichtungsführung)", "Mostrar el marco de exportación en la vista (guía de encuadre)");
        Add(t, "tt.addfav", "Save current view to favorites (JSON file)", "Enregistrer la vue dans les favoris (JSON)", "Salva la vista nei preferiti (JSON)", "Ansicht in Favoriten speichern (JSON)", "Guardar la vista en favoritas (JSON)");
        Add(t, "tt.favs", "Go to a saved favorite zone", "Aller à une zone favorite", "Vai a una zona preferita", "Zu gespeicherter Favoritenzone", "Ir a una zona favorita");
        Add(t, "tt.delfav", "Delete a favorite zone file", "Supprimer un fichier favori", "Elimina un file preferito", "Favoritenzonendatei löschen", "Eliminar un archivo de favorita");
        Add(t, "tt.undo", "Go to the previous view (Ctrl+Z)", "Vue précédente (Ctrl+Z)", "Vista precedente (Ctrl+Z)", "Zur vorherigen Ansicht (Strg+Z)", "Vista anterior (Ctrl+Z)");
        Add(t, "tt.redo", "Go to the next view (Ctrl+Shift+Z)", "Vue suivante (Ctrl+Maj+Z)", "Vista successiva (Ctrl+Shift+Z)", "Zur nächsten Ansicht (Strg+Umschalt+Z)", "Vista siguiente (Ctrl+Mayús+Z)");
        Add(t, "tt.cut", "Cut the selected text in the focused field (Ctrl+X)", "Couper la sélection dans le champ actif (Ctrl+X)", "Taglia la selezione nel campo attivo (Ctrl+X)", "Ausgewählten Text im aktiven Feld ausschneiden (Ctrl+X)", "Cortar la selección en el campo activo (Ctrl+X)");
        Add(t, "tt.copy", "Copy the selected text in the focused field (Ctrl+C)", "Copier la sélection dans le champ actif (Ctrl+C)", "Copia la selezione nel campo attivo (Ctrl+C)", "Ausgewählten Text im aktiven Feld kopieren (Ctrl+C)", "Copiar la selección en el campo activo (Ctrl+C)");
        Add(t, "tt.paste", "Paste into the focused field (Ctrl+V)", "Coller dans le champ actif (Ctrl+V)", "Incolla nel campo attivo (Ctrl+V)", "In aktives Feld einfügen (Ctrl+V)", "Pegar en el campo activo (Ctrl+V)");
        Add(t, "tt.selall", "Select all text in the focused field (Ctrl+A)", "Tout sélectionner dans le champ actif (Ctrl+A)", "Seleziona tutto nel campo attivo (Ctrl+A)", "Gesamten Text im aktiven Feld auswählen (Ctrl+A)", "Seleccionar todo en el campo activo (Ctrl+A)");
        Add(t, "tt.frameitem", "Show this export size frame in the view (framing guide)", "Afficher ce cadre d'export dans la vue (guide de cadrage)", "Mostra questo frame di export nella vista (guida di inquadratura)", "Diesen Exportrahmen in der Ansicht anzeigen (Ausrichtungsführung)", "Mostrar este marco de exportación en la vista (guía de encuadre)");
        Add(t, "tt.bstart", "Run the standard 8-second benchmark", "Lancer le benchmark standard (8 s)", "Avvia il benchmark standard (8 s)", "Standard-Benchmark (8 s) starten", "Iniciar la prueba estándar (8 s)");
        Add(t, "tt.dstart", "Start rendering (tiled 512×512, cancellable)", "Démarrer le rendu (tuiles 512×512, annulable)", "Avvia il rendering (tile 512×512, annullabile)", "Rendern starten (512×512-Kacheln, abbrechbar)", "Iniciar el renderizado (mosaicos 512×512, cancelable)");
        Add(t, "tt.bclose", "Close this dialog (Esc during a job cancels it)", "Fermer ce dialogue (Échap pendant un travail l'annule)", "Chiudi questa finestra (Esc durante un lavoro lo annulla)", "Dialog schließen (Esc während eines Jobs bricht ab)", "Cerrar este diálogo (Esc durante un trabajo lo cancela)");
        Add(t, "tt.bcsv", "Append the measured result to a CSV file (one row per run)", "Ajouter le résultat mesuré à un CSV (une ligne par mesure)", "Aggiungi il risultato misurato a un CSV (una riga per misura)", "Messwert an CSV anhängen (eine Zeile pro Lauf)", "Añadir el resultado medido a un CSV (una fila por ejecución)");
        Add(t, "tt.bchart", "Historical reference bars and the current result (MPixel/s)", "Barres de référence historiques et résultat courant (MPixel/s)", "Barre di riferimento storiche e risultato corrente (MPixel/s)", "Historische Referenzbalken und aktuelles Ergebnis (MPixel/s)", "Barras de referencia históricas y resultado actual (MPixel/s)");
        Add(t, "tt.bprev", "First frame of the benchmark zone (960×540, AA 1x)", "Première image de la zone de benchmark (960×540, AA 1x)", "Primo fotogramma della zona di benchmark (960×540, AA 1x)", "Erster Frame der Benchmark-Zone (960×540, AA 1x)", "Primer fotograma de la zona de prueba (960×540, AA 1x)");
        Add(t, "tt.epreset", "Output size preset (typing W×H switches to Custom)", "Préréglage de taille (saisir L×H passe en Personnalisé)", "Predefinito di dimensione (digitare L×A passa a Personalizzato)", "Größen-Voreinstellung (B×H tippen wechselt zu Benutzerdefiniert)", "Ajuste de tamaño (escribir A×A cambia a Personalizado)");
        Add(t, "tt.esize", "Custom output size (integers 320…16384 px per side)", "Taille personnalisée (entiers 320…16384 px par côté)", "Dimensione personalizzata (interi 320…16384 px per lato)", "Eigene Ausgabegröße (Ganzzahlen 320…16384 px pro Seite)", "Tamaño personalizado (enteros 320…16384 px por lado)");
        Add(t, "tt.eaa", "Antialiasing: As view, or fixed 1x/2x/4x/8x supersampling", "Anticrénelage : comme la vue, ou suréchantillonnage fixe 1x/2x/4x/8x", "Antialiasing: come la vista, o supersampling fisso 1x/2x/4x/8x", "Antialiasing: wie Ansicht, oder festes 1x/2x/4x/8x Supersampling", "Antialiasing: como la vista, o supermuestreo fijo 1x/2x/4x/8x");
        Add(t, "tt.vframes", "Frames of the zoom video (current view to full set)", "Images de la vidéo de zoom (vue actuelle vers l'ensemble complet)", "Fotogrammi del video zoom (dalla vista corrente all'insieme completo)", "Frames des Zoomvideos (von der aktuellen Ansicht zur vollen Menge)", "Fotogramas del video de zoom (desde la vista actual al conjunto completo)");
        Add(t, "tt.vfps", "Frames per second of the encoded MP4 (24/30/60)", "Images par seconde du MP4 (24/30/60)", "Fotogrammi al secondo del MP4 (24/30/60)", "Frames pro Sekunde des MP4 (24/30/60)", "Fotogramas por segundo del MP4 (24/30/60)");
        Add(t, "tt.vopen", "Open the kept PNG sequence folder (ffmpeg absent)", "Ouvrir le dossier de la séquence PNG conservée (ffmpeg absent)", "Apri la cartella della sequenza PNG mantenuta (ffmpeg assente)", "Ordner mit erhaltener PNG-Sequenz öffnen (ffmpeg fehlt)", "Abrir la carpeta de la secuencia PNG conservada (falta ffmpeg)");
        Add(t, "tt.lcopy", "Copy the whole diagnostics text to the clipboard", "Copier tout le texte de diagnostic dans le presse-papiers", "Copia tutto il testo di diagnostica negli appunti", "Gesamten Diagnosetext in die Zwischenablage kopieren", "Copiar todo el texto de diagnóstico al portapapeles");
        Add(t, "tt.ltext", "Diagnostics text (engine, GPU, settings, event log)", "Texte de diagnostic (moteur, GPU, paramètres, journal)", "Testo di diagnostica (motore, GPU, impostazioni, registro)", "Diagnosetext (Engine, GPU, Einstellungen, Ereignisprotokoll)", "Texto de diagnóstico (motor, GPU, ajustes, registro)");
        // Benchmark dialog
        Add(t, "b.title", "Benchmark", "Benchmark", "Benchmark", "Benchmark", "Prueba");
        Add(t, "b.start", "Start", "Démarrer", "Avvia", "Start", "Iniciar");
        Add(t, "b.apply", "Apply", "Appliquer", "Applica", "Übernehmen", "Aplicar");
        Add(t, "b.cancel", "Cancel", "Annuler", "Annulla", "Abbrechen", "Cancelar");
        Add(t, "b.close", "Close", "Fermer", "Chiudi", "Schließen", "Cerrar");
        Add(t, "b.csv", "Export CSV", "Exporter CSV", "Esporta CSV", "CSV exportieren", "Exportar CSV");
        Add(t, "b.prev", "Rendering preview…", "Rendu de l'aperçu…", "Rendering anteprima…", "Vorschau wird gerendert…", "Generando vista previa…");
        Add(t, "b.info", "Engine: {0}{1}\nZone {2}x{3} {4}x AA = {5}x{6} elementary samples without averaging, {7} max iterations, scale {8}, precision {9} — minimum duration {10} seconds (DirectX offscreen, no Present).",
            "Moteur : {0}{1}\nZone {2}x{3} AA {4}x = {5}x{6} échantillons sans moyenne, {7} itér. max, échelle {8}, précision {9} — durée min. {10} s (DirectX hors écran).",
            "Motore: {0}{1}\nZona {2}x{3} AA {4}x = {5}x{6} campioni senza media, {7} iter. max, scala {8}, precisione {9} — durata min. {10} s (DirectX fuori schermo).",
            "Engine: {0}{1}\nZone {2}x{3} {4}x AA = {5}x{6} Samples ohne Mittelung, {7} max. Iterationen, Maßstab {8}, Präzision {9} — Mindestdauer {10} s (DirectX offscreen).",
            "Motor: {0}{1}\nZona {2}x{3} AA {4}x = {5}x{6} muestras sin promediar, {7} iter. máx., escala {8}, precisión {9} — duración mín. {10} s (DirectX sin presentar).");
        Add(t, "b.frame1", "{0} frame", "{0} image", "{0} fotogramma", "{0} Frame", "{0} fotograma");
        Add(t, "b.framen", "{0} frames", "{0} images", "{0} fotogrammi", "{0} Frames", "{0} fotogramas");
        Add(t, "b.fps", "({0} frame/s)", "({0} image/s)", "({0} fps)", "({0} Frames/s)", "({0} fotog./s)");
        Add(t, "b.detail", "{0} {1}x{2} AA{3}x in {4} s on {5}", "{0} {1}x{2} AA{3}x en {4} s sur {5}", "{0} {1}x{2} AA{3}x in {4} s su {5}", "{0} {1}x{2} AA{3}x in {4} s auf {5}", "{0} {1}x{2} AA{3}x en {4} s en {5}");
        Add(t, "b.csvok", "CSV: row appended to {0}", "CSV : ligne ajoutée à {0}", "CSV: riga aggiunta a {0}", "CSV: Zeile angehängt an {0}", "CSV: fila añadida a {0}");
        Add(t, "b.csverr", "CSV failed: {0}", "Échec CSV : {0}", "CSV non riuscito: {0}", "CSV fehlgeschlagen: {0}", "Falló CSV: {0}");
        Add(t, "b.live0", "0%  |  —", "0 %  |  —", "0%  |  —", "0 %  |  —", "0 %  |  —");
        // Export dialog
        Add(t, "e.title", "Export high-resolution PNG", "Exporter PNG haute résolution", "Esporta PNG ad alta risoluzione", "PNG in Hochauflösung exportieren", "Exportar PNG de alta resolución");
        Add(t, "e.preset", "Preset:", "Préréglage :", "Predefinito:", "Voreinstellung:", "Ajuste:");
        Add(t, "e.p0", "Screen Proportions", "Proportions écran", "Proporzioni schermo", "Bildschirmproportionen", "Proporciones pantalla");
        Add(t, "e.p1", "Full HD (1920×1080)", "Full HD (1920×1080)", "Full HD (1920×1080)", "Full HD (1920×1080)", "Full HD (1920×1080)");
        Add(t, "e.p2", "2K (2560×1440)", "2K (2560×1440)", "2K (2560×1440)", "2K (2560×1440)", "2K (2560×1440)");
        Add(t, "e.p3", "4K (3840×2160)", "4K (3840×2160)", "4K (3840×2160)", "4K (3840×2160)", "4K (3840×2160)");
        Add(t, "e.p4", "8K (7680×4320)", "8K (7680×4320)", "8K (7680×4320)", "8K (7680×4320)", "8K (7680×4320)");
        Add(t, "e.p5", "Double 4K (7680×2160)", "Double 4K (7680×2160)", "Doppio 4K (7680×2160)", "Doppel-4K (7680×2160)", "Doble 4K (7680×2160)");
        Add(t, "e.p6", "Motorola Edge 50 Fusion (1080×2400)", "Motorola Edge 50 Fusion (1080×2400)", "Motorola Edge 50 Fusion (1080×2400)", "Motorola Edge 50 Fusion (1080×2400)", "Motorola Edge 50 Fusion (1080×2400)");
        Add(t, "e.p7", "Motorola Edge 70 Pro (1272×2772)", "Motorola Edge 70 Pro (1272×2772)", "Motorola Edge 70 Pro (1272×2772)", "Motorola Edge 70 Pro (1272×2772)", "Motorola Edge 70 Pro (1272×2772)");
        Add(t, "e.p8", "OnePlus 8 Pro (1440×3168)", "OnePlus 8 Pro (1440×3168)", "OnePlus 8 Pro (1440×3168)", "OnePlus 8 Pro (1440×3168)", "OnePlus 8 Pro (1440×3168)");
        Add(t, "e.p9", "OnePlus 5 (1080×1920)", "OnePlus 5 (1080×1920)", "OnePlus 5 (1080×1920)", "OnePlus 5 (1080×1920)", "OnePlus 5 (1080×1920)");
        Add(t, "e.p10", "Custom…", "Personnalisé…", "Personalizzato…", "Benutzerdefiniert…", "Personalizado…");
        Add(t, "e.size", "Width × height:", "Largeur × hauteur :", "Larghezza × altezza:", "Breite × Höhe:", "Ancho × alto:");
        Add(t, "e.by", "×", "×", "×", "×", "×");
        Add(t, "e.aa", "Antialiasing:", "Anticrénelage :", "Antialiasing:", "Antialiasing:", "Antialiasing:");
        Add(t, "e.a0", "As view", "Comme la vue", "Come la vista", "Wie Ansicht", "Como la vista");
        Add(t, "e.prec", "Precision:", "Précision :", "Precisione:", "Präzision:", "Precisión:");
        Add(t, "e.p32", "32-bit", "32 bits", "32 bit", "32-Bit", "32 bits");
        Add(t, "e.p64", "64-bit (slow)", "64 bits (lent)", "64 bit (lento)", "64-Bit (langsam)", "64 bits (lento)");
        Add(t, "e.info", "{0}×{1} ({2} MPixel), AA{3}x — {4} MPixel of samples.", "{0}×{1} ({2} MPixel), AA{3}x — {4} MPixel d'échantillons.", "{0}×{1} ({2} MPixel), AA{3}x — {4} MPixel di campioni.", "{0}×{1} ({2} MPixel), AA{3}x — {4} MPixel an Samples.", "{0}×{1} ({2} MPixel), AA{3}x — {4} MPixel de muestras.");
        Add(t, "e.rendering", "Rendering {0}×{1} AA{2}x…", "Rendu {0}×{1} AA{2}x…", "Rendering {0}×{1} AA{2}x…", "Rendere {0}×{1} AA{2}x…", "Generando {0}×{1} AA{2}x…");
        Add(t, "e.saved", "Saved {0}×{1} AA{2}x to {3}", "Enregistré {0}×{1} AA{2}x dans {3}", "Salvato {0}×{1} AA{2}x in {3}", "{0}×{1} AA{2}x gespeichert in {3}", "Guardado {0}×{1} AA{2}x en {3}");
        Add(t, "e.failed", "Render failed.", "Échec du rendu.", "Rendering non riuscito.", "Rendern fehlgeschlagen.", "Falló el render.");
        Add(t, "e.cancelled", "Cancelled.", "Annulé.", "Annullato.", "Abgebrochen.", "Cancelado.");
        Add(t, "e.invalid", "Custom dimensions: integers 320…16384 px.", "Dimensions perso : entiers 320…16384 px.", "Dimensioni personalizzate: interi 320…16384 px.", "Eigene Größe: Ganzzahlen 320…16384 px.", "Dimensiones personalizadas: enteros 320…16384 px.");
        Add(t, "e.error", "Error: {0}", "Erreur : {0}", "Errore: {0}", "Fehler: {0}", "Error: {0}");
        // Zoom video dialog
        Add(t, "v.title", "Export zoom video", "Exporter vidéo du zoom", "Esporta video zoom", "Zoomvideo exportieren", "Exportar video del zoom");
        Add(t, "v.frames", "Frame:", "Images :", "Fotogrammi:", "Frames:", "Fotogramas:");
        Add(t, "v.fps", "   FPS:", "   IPS :", "   FPS:", "   FPS:", "   FPS:");
        Add(t, "v.aa", "Antialiasing:", "Anticrénelage :", "Antialiasing:", "Antialiasing:", "Antialiasing:");
        Add(t, "v.prec", "Precision:", "Précision :", "Precisione:", "Präzision:", "Precisión:");
        Add(t, "v.start", "Start", "Démarrer", "Avvia", "Start", "Iniciar");
        Add(t, "v.cancel", "Cancel", "Annuler", "Annulla", "Abbrechen", "Cancelar");
        Add(t, "v.close", "Close", "Fermer", "Chiudi", "Schließen", "Cerrar");
        Add(t, "v.open", "Open…", "Ouvrir…", "Apri…", "Öffnen…", "Abrir…");
        Add(t, "v.progress", "Frame {0}/{1}…", "Image {0}/{1}…", "Fotogramma {0}/{1}…", "Frame {0}/{1}…", "Fotograma {0}/{1}…");
        Add(t, "v.saved", "Video saved: {0} ({1} {2}, {3} fps)", "Vidéo enregistrée : {0} ({1} {2}, {3} ips)", "Video salvato: {0} ({1} {2}, {3} fps)", "Video gespeichert: {0} ({1} {2}, {3} fps)", "Video guardado: {0} ({1} {2}, {3} fps)");
        Add(t, "v.noffmpeg", "ffmpeg absent: PNG sequence in {0}", "ffmpeg absent : séquence PNG dans {0}", "ffmpeg assente: sequenza PNG in {0}", "ffmpeg fehlt: PNG-Sequenz in {0}", "falta ffmpeg: secuencia PNG en {0}");
        Add(t, "v.encoding", "Encoding MP4…", "Encodage MP4…", "Codifica MP4…", "MP4 wird kodiert…", "Codificando MP4…");
        Add(t, "v.cancelled", "Cancelled.", "Annulé.", "Annullato.", "Abgebrochen.", "Cancelado.");
        Add(t, "v.openerr", "Open failed: {0}", "Échec d'ouverture : {0}", "Apertura non riuscita: {0}", "Öffnen fehlgeschlagen: {0}", "Falló apertura: {0}");
        Add(t, "v.blocked", "You are already at the full set: frame a region first to generate the video.", "Déjà sur l'ensemble complet : cadrez d'abord une zone pour la vidéo.", "Già sull'insieme completo: inquadra prima una zona per il video.", "Bereits auf der vollen Menge: erst einen Bereich für das Video wählen.", "Ya está en el conjunto completo: encuadre primero una zona para el video.");
        // Log dialog
        Add(t, "l.title", "Log / Diagnostics", "Journal / Diagnostics", "Registro / Diagnostica", "Protokoll / Diagnose", "Registro / Diagnóstico");
        Add(t, "l.copy", "Copy to clipboard", "Copier", "Copia negli appunti", "In Zwischenablage kopieren", "Copiar al portapapeles");
        Add(t, "l.close", "Close", "Fermer", "Chiudi", "Schließen", "Cerrar");
        Add(t, "l.copied", "Copied!", "Copié !", "Copiato!", "Kopiert!", "¡Copiado!");
        Add(t, "l.hdr", "Mandelbrot Set Viewer   v{0}", "Mandelbrot Set Viewer   v{0}", "Mandelbrot Set Viewer   v{0}", "Mandelbrot Set Viewer   v{0}", "Mandelbrot Set Viewer   v{0}");
        Add(t, "l.opened", "Opened at: {0}", "Ouvert le : {0}", "Aperto il: {0}", "Geöffnet am: {0}", "Abierto el: {0}");
        Add(t, "l.os", "OS: {0}", "OS : {0}", "OS: {0}", "BS: {0}", "SO: {0}");
        Add(t, "l.rt", "Runtime .NET: {0}", "Runtime .NET : {0}", "Runtime .NET: {0}", ".NET-Laufzeit: {0}", "Runtime .NET: {0}");
        Add(t, "l.engine", "=== Engine ===", "=== Moteur ===", "=== Motore ===", "=== Engine ===", "=== Motor ===");
        Add(t, "l.selected", "Selected: {0}", "Choisi : {0}", "Selezionato: {0}", "Gewählt: {0}", "Elegido: {0}");
        Add(t, "l.inuse", "In use: {0}", "Utilisé : {0}", "In uso: {0}", "In Benutzung: {0}", "En uso: {0}");
        Add(t, "l.simd", "CPU SIMD: {0}", "SIMD CPU : {0}", "SIMD CPU: {0}", "CPU-SIMD: {0}", "SIMD CPU: {0}");
        Add(t, "l.dx", "=== DirectX (D3D11) ===", "=== DirectX (D3D11) ===", "=== DirectX (D3D11) ===", "=== DirectX (D3D11) ===", "=== DirectX (D3D11) ===");
        Add(t, "l.cuda", "=== CUDA (native) ===", "=== CUDA (natif) ===", "=== CUDA (nativo) ===", "=== CUDA (nativ) ===", "=== CUDA (nativo) ===");
        Add(t, "l.ready", "Ready: {0}", "Prêt : {0}", "Pronto: {0}", "Bereit: {0}", "Listo: {0}");
        Add(t, "l.card", "Card in use: {0}", "Carte utilisée : {0}", "Scheda in uso: {0}", "Karte in Benutzung: {0}", "Tarjeta en uso: {0}");
        Add(t, "l.lasterr", "Last error: {0}", "Dernière erreur : {0}", "Ultimo errore: {0}", "Letzter Fehler: {0}", "Último error: {0}");
        Add(t, "l.dxgi", "DXGI cards: {0}", "Cartes DXGI : {0}", "Schede DXGI: {0}", "DXGI-Karten: {0}", "Tarjetas DXGI: {0}");
        Add(t, "l.denum", "DXGI enum error: {0}", "Erreur énum. DXGI : {0}", "Errore enum. DXGI: {0}", "DXGI-Aufzählungsfehler: {0}", "Error enum. DXGI: {0}");
        Add(t, "l.devuse", "Device in use: {0}", "Appareil utilisé : {0}", "Dispositivo in uso: {0}", "Gerät in Benutzung: {0}", "Dispositivo en uso: {0}");
        Add(t, "l.details", "Details: {0}", "Détails : {0}", "Dettagli: {0}", "Details: {0}", "Detalles: {0}");
        Add(t, "l.devcuda", "Device CUDA: {0}", "Appareils CUDA : {0}", "Dispositivi CUDA: {0}", "CUDA-Geräte: {0}", "Dispositivos CUDA: {0}");
        Add(t, "l.yes", "yes", "oui", "sì", "ja", "sí");
        Add(t, "l.no", "NO", "NON", "NO", "NEIN", "NO");
        Add(t, "l.none", "(none)", "(aucun)", "(nessuno)", "(keine)", "(ninguno)");
        Add(t, "l.gpusel", "=== GPU selection ===", "=== Choix GPU ===", "=== Selezione GPU ===", "=== GPU-Auswahl ===", "=== Selección GPU ===");
        Add(t, "l.selcard", "Selected card: {0}", "Carte choisie : {0}", "Scheda scelta: {0}", "Gewählte Karte: {0}", "Tarjeta elegida: {0}");
        Add(t, "l.selprec", "Precision (CPU/CUDA): {0}", "Précision (CPU/CUDA) : {0}", "Precisione (CPU/CUDA): {0}", "Präzision (CPU/CUDA): {0}", "Precisión (CPU/CUDA): {0}");
        Add(t, "l.saved", "=== Saved settings ===", "=== Paramètres ===", "=== Impostazioni ===", "=== Gespeicherte Einstellungen ===", "=== Ajustes guardados ===");
        Add(t, "l.sengine", "Engine: {0}", "Moteur : {0}", "Motore: {0}", "Engine: {0}", "Motor: {0}");
        Add(t, "l.sgpio", "GPU: {0}", "GPU : {0}", "GPU: {0}", "GPU: {0}", "GPU: {0}");
        Add(t, "l.spai", "Palette: {0}    AA: {1}    Iterations: {2} (auto = {3})", "Palette : {0}    AA : {1}    Itérations : {2} (auto = {3})", "Tavolozza: {0}    AA: {1}    Iterazioni: {2} (auto = {3})", "Palette: {0}    AA: {1}    Iterationen: {2} (auto = {3})", "Paleta: {0}    AA: {1}    Iteraciones: {2} (auto = {3})");
        Add(t, "l.ssingle", "Precision (Single): {0}", "Précision (Single) : {0}", "Precisione (Single): {0}", "Präzision (Single): {0}", "Precisión (Single): {0}");
        Add(t, "l.evlog", "=== Event log ===", "=== Journal ===", "=== Registro ===", "=== Ereignisprotokoll ===", "=== Registro ===");
        Add(t, "l.empty", "(empty)", "(vide)", "(vuoto)", "(leer)", "(vacío)");
        // About box
        Add(t, "a.body", "Mandelbrot Set Viewer v{0}\nEngine: {1}\n\nExplore the fractal z = z² + c with smooth coloring.\n\nLeft click: zoom in 2x at point\nRight click: zoom out 2x at point\nWheel: zoom at cursor\nDrag: pan the view\nR: reset | S: save PNG | +/-: iterations | Arrows: pan\nAlt+Left/Right: view history | View menu: favorite zones (Ctrl+D)\nCtrl+J: Julia mode (click = sets c, zoom/pan unchanged)\nPalette from dropdown (Fire, Ice, Thermal, Ocean, Violet, Desert, Forest)\nAuto iterations: checkbox, grow with zoom level\nAA: 1x off, 2x/4x/8x with nearby pixel averaging\nEngines: CPU, CUDA (compute) or DirectX (realtime, float)\nGPU: choose video card from dropdown (Auto = most powerful)\n\nFile menu: save/load zone as JSON.",
            "Mandelbrot Set Viewer v{0}\nMoteur : {1}\n\nExplorez la fractale z = z² + c en couleurs lissées.\n\nClic gauche : zoom x2 au point\nClic droit : zoom arrière x2\nMolette : zoom au curseur\nGlisser : déplacer la vue\nR : réinitialiser | S : enregistrer PNG | +/- : itérations | Flèches : déplacer\nAlt+Gauche/Droite : historique | Menu Affichage : favoris (Ctrl+D)\nCtrl+J : mode Julia (clic = définit c)\nPalette (Fire, Ice, Thermal, Ocean, Violet, Desert, Forest)\nItérations auto : croissent avec le zoom\nAA : 1x off, 2x/4x/8x moyenne des voisins\nMoteurs : CPU, CUDA (calcul) ou DirectX (temps réel, float)\nGPU : choisir la carte (Auto = la plus puissante)\n\nMenu Fichier : zone en JSON.",
            "Mandelbrot Set Viewer v{0}\nMotore: {1}\n\nEsplora il frattale z = z² + c con colori sfumati.\n\nClick sinistro: zoom 2x sul punto\nClick destro: zoom 0.5x sul punto\nRotella: zoom sul cursore\nTrascina: panoramica\nR: reimposta | S: salva PNG | +/-: iterazioni | Frecce: panoramica\nAlt+Sinistra/Destra: cronologia | Menu Visualizza: preferiti (Ctrl+D)\nCtrl+J: modalità Julia (click = imposta c)\nTavolozza (Fire, Ice, Thermal, Ocean, Violet, Desert, Forest)\nIterazioni auto: crescono con lo zoom\nAA: 1x off, 2x/4x/8x media dei vicini\nMotori: CPU, CUDA (calcolo) o DirectX (tempo reale, float)\nGPU: scegli la scheda (Auto = la più potente)\n\nMenu File: zona in JSON.",
            "Mandelbrot Set Viewer v{0}\nEngine: {1}\n\nFraktal z = z² + c mit weichen Farben erkunden.\n\nLinksklick: 2x-Zoom am Punkt\nRechtsklick: 2x-Rauszoomen am Punkt\nRad: Zoom am Cursor\nZiehen: Ansicht schwenken\nR: Zurücksetzen | S: PNG speichern | +/-: Iterationen | Pfeile: Schwenken\nAlt+Links/Rechts: Verlauf | Menü Ansicht: Favoriten (Ctrl+D)\nCtrl+J: Julia-Modus (Klick = setzt c)\nPalette (Fire, Ice, Thermal, Ocean, Violet, Desert, Forest)\nAuto-Iterationen: wachsen mit Zoom\nAA: 1x aus, 2x/4x/8x Mittel der Nachbarn\nEngines: CPU, CUDA (Compute) oder DirectX (Echtzeit, float)\nGPU: Karte wählen (Auto = stärkste)\n\nDateimenü: Zone als JSON.",
            "Mandelbrot Set Viewer v{0}\nMotor: {1}\n\nExplore el fractal z = z² + c con colores suaves.\n\nClic izquierdo: zoom 2x en el punto\nClic derecho: alejar 2x en el punto\nRueda: zoom en el cursor\nArrastrar: desplazar la vista\nR: restablecer | S: guardar PNG | +/-: iteraciones | Flechas: desplazar\nAlt+Izq./Der.: historial | Menú Ver: favoritas (Ctrl+D)\nCtrl+J: modo Julia (clic = fija c)\nPaleta (Fire, Ice, Thermal, Ocean, Violet, Desert, Forest)\nIteraciones auto: crecen con el zoom\nAA: 1x off, 2x/4x/8x promedio de vecinos\nMotores: CPU, CUDA (cómputo) o DirectX (tiempo real, float)\nGPU: elegir tarjeta (Auto = la más potente)\n\nMenú Archivo: zona en JSON.");
        Add(t, "s.nocuda", "CUDA not available: {0}", "CUDA indisponible : {0}", "CUDA non disponibile: {0}", "CUDA nicht verfügbar: {0}", "CUDA no disponible: {0}");
        Add(t, "s.nodx", "DirectX not available: {0}", "DirectX indisponible : {0}", "DirectX non disponibile: {0}", "DirectX nicht verfügbar: {0}", "DirectX no disponible: {0}");
        Add(t, "d.loadzone", "Load zone", "Charger zone", "Carica zona", "Zone laden", "Cargar zona");
        Add(t, "g.zonebad", "The file does not contain a valid zone.", "Le fichier ne contient pas une zone valide.", "Il file non contiene una zona valida.", "Die Datei enthält keine gültige Zone.", "El archivo no contiene una zona válida.");
        Add(t, "b.noteCuda", " (CUDA not ready, using CPU)", " (CUDA pas prêt, CPU utilisée)", " (CUDA non pronto, uso CPU)", " (CUDA nicht bereit, CPU wird verwendet)", " (CUDA no listo, usando CPU)");
        Add(t, "b.noteDx", " (DirectX not ready, using CPU)", " (DirectX pas prêt, CPU utilisée)", " (DirectX non pronto, uso CPU)", " (DirectX nicht bereit, CPU wird verwendet)", " (DirectX no listo, usando CPU)");
        Add(t, "b.detailDx", "{0} {1} {2}x{3} AA{4}x in {5} s on {6}", "{0} {1} {2}x{3} AA{4}x en {5} s sur {6}", "{0} {1} {2}x{3} AA{4}x in {5} s su {6}", "{0} {1} {2}x{3} AA{4}x in {5} s auf {6}", "{0} {1} {2}x{3} AA{4}x en {5} s en {6}");
        Add(t, "e.engline", "Engine: {0} — {1}, {2}, {3} iterations. ", "Moteur : {0} — {1}, {2}, {3} itérations. ", "Motore: {0} — {1}, {2}, {3} iterazioni. ", "Engine: {0} — {1}, {2}, {3} Iterationen. ", "Motor: {0} — {1}, {2}, {3} iteraciones. ");
        Add(t, "e.tilenote", "Render tiled 512×512: AA unchanged even at high resolutions.", "Rendu par tuiles 512×512 : AA inchangé même en haute résolution.", "Rendering a tile 512×512: AA invariato anche ad alte risoluzioni.", "Gekacheltes Rendern 512×512: AA auch bei hohen Auflösungen unverändert.", "Renderizado por mosaicos 512×512: AA sin cambios incluso a altas resoluciones.");
        Add(t, "e.julia", "Julia c={0} {1}", "Julia c={0} {1}", "Julia c={0} {1}", "Julia c={0} {1}", "Julia c={0} {1}");
        Add(t, "e.mandel", "Mandelbrot", "Mandelbrot", "Mandelbrot", "Mandelbrot", "Mandelbrot");
        Add(t, "v.info", "From the current view to the full set ({0}×{1} AA{2}x, {3}, {4}, auto iter): ffmpeg {5}", "De la vue actuelle à l'ensemble complet ({0}×{1} AA{2}x, {3}, {4}, itérations auto) : ffmpeg {5}", "Dalla vista corrente all'insieme completo ({0}×{1} AA{2}x, {3}, {4}, iter. auto): ffmpeg {5}", "Von der aktuellen Ansicht zur vollen Menge ({0}×{1} AA{2}x, {3}, {4}, Auto-Iter.): ffmpeg {5}", "Desde la vista actual al conjunto completo ({0}×{1} AA{2}x, {3}, {4}, iter. auto): ffmpeg {5}");
        Add(t, "v.ffound", "found → direct MP4.", "trouvé → MP4 direct.", "trovato → MP4 diretto.", "gefunden → direkt MP4.", "encontrado → MP4 directo.");
        Add(t, "v.fnofound", "absent → PNG sequence remains.", "absent → la séquence PNG reste.", "assente → resta la sequenza PNG.", "fehlt → PNG-Sequenz bleibt.", "ausente → queda la secuencia PNG.");
        Add(t, "v.noframes", "No rendered frames to encode.", "Aucune image à encoder.", "Nessun fotogramma da codificare.", "Keine gerenderten Frames zum Kodieren.", "No hay fotogramas para codificar.");
        Add(t, "v.ffail", "ffmpeg failed (exit {0}): {1}", "Échec ffmpeg (sortie {0}) : {1}", "ffmpeg non riuscito (uscita {0}): {1}", "ffmpeg fehlgeschlagen (Exit {0}): {1}", "falló ffmpeg (salida {0}): {1}");
        Add(t, "v.fftimeout", "ffmpeg timed out after {0} s, killed", "ffmpeg expiré après {0} s, tué", "ffmpeg scaduto dopo {0} s, terminato", "ffmpeg Zeitüberschreitung nach {0} s, beendet", "ffmpeg agotó {0} s, terminado");
        Add(t, "s.initfail", "initialization failed", "échec d'initialisation", "inizializzazione non riuscita", "Initialisierung fehlgeschlagen", "falló la inicialización");
        Add(t, "s.nodev", "no device available", "aucun appareil disponible", "nessun dispositivo disponibile", "kein Gerät verfügbar", "ningún dispositivo disponible");
        Add(t, "s.gpudx", "GPU: {0} (DirectX)", "GPU : {0} (DirectX)", "GPU: {0} (DirectX)", "GPU: {0} (DirectX)", "GPU: {0} (DirectX)");
        Add(t, "s.gpucuda", "GPU: {0} (CUDA {1})", "GPU : {0} (CUDA {1})", "GPU: {0} (CUDA {1})", "GPU: {0} (CUDA {1})", "GPU: {0} (CUDA {1})");
        Add(t, "s.gpulate", "GPU: {0} ({1} engine, will apply on engine change)", "GPU : {0} (moteur {1}, appliqué au changement)", "GPU: {0} (motore {1}, applicato al cambio)", "GPU: {0} (Engine {1}, wird bei Wechsel übernommen)", "GPU: {0} (motor {1}, se aplicará al cambiar)");
        Add(t, "s.dxerr", "DirectX: {0}", "DirectX : {0}", "DirectX: {0}", "DirectX: {0}", "DirectX: {0}");
        Add(t, "s.cudaerr", "CUDA: {0}", "CUDA : {0}", "CUDA: {0}", "CUDA: {0}", "CUDA: {0}");
        Add(t, "s.dxon", "DirectX on '{0}': {1}", "DirectX sur « {0} » : {1}", "DirectX su '{0}': {1}", "DirectX auf '{0}': {1}", "DirectX en '{0}': {1}");
        Add(t, "s.cudaon", "CUDA on '{0}': {1}", "CUDA sur « {0} » : {1}", "CUDA su '{0}': {1}", "CUDA auf '{0}': {1}", "CUDA en '{0}': {1}");
        Add(t, "a.engdx", "DirectX realtime (float)", "DirectX temps réel (float)", "DirectX in tempo reale (float)", "DirectX Echtzeit (float)", "DirectX en tiempo real (float)");
        Add(t, "a.engcuda", "CUDA ({0})", "CUDA ({0})", "CUDA ({0})", "CUDA ({0})", "CUDA ({0})");
        Add(t, "a.engcpu", "CPU multicore ({0})", "CPU multicœur ({0})", "CPU multicore ({0})", "CPU-Multicore ({0})", "CPU multinúcleo ({0})");
        Add(t, "b.result", "Result", "Résultat", "Risultato", "Ergebnis", "Resultado");
        Add(t, "b.charttitle", "Performance comparison (MPixel/s)", "Comparaison des performances (MPixel/s)", "Confronto prestazioni (MPixel/s)", "Leistungsvergleich (MPixel/s)", "Comparación de rendimiento (MPixel/s)");
        Add(t, "f.png", "PNG image (*.png)|*.png", "Image PNG (*.png)|*.png", "Immagine PNG (*.png)|*.png", "PNG-Bild (*.png)|*.png", "Imagen PNG (*.png)|*.png");
        Add(t, "f.zone", "Mandelbrot Zone (*.json)|*.json", "Zone Mandelbrot (*.json)|*.json", "Zona Mandelbrot (*.json)|*.json", "Mandelbrot-Zone (*.json)|*.json", "Zona Mandelbrot (*.json)|*.json");
        Add(t, "f.csv", "CSV (*.csv)|*.csv", "CSV (*.csv)|*.csv", "CSV (*.csv)|*.csv", "CSV (*.csv)|*.csv", "CSV (*.csv)|*.csv");
        Add(t, "f.mp4", "MP4 video (*.mp4)|*.mp4", "Vidéo MP4 (*.mp4)|*.mp4", "Video MP4 (*.mp4)|*.mp4", "MP4-Video (*.mp4)|*.mp4", "Vídeo MP4 (*.mp4)|*.mp4");
        return t;
    }
}
