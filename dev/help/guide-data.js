'use strict';
// Original, newly authored guides for the macOS wrapper.
const guides = {
  "EN": {
    "name": "English",
    "ui": [
      "A-Train III Guide",
      "Construction Set Guide",
      "Search the guide",
      "Home",
      "Back",
      "Forward",
      "Contents",
      "Plan your railway",
      "Create your own world",
      "Search results",
      "No matching topics"
    ],
    "game": [
      {
        "title": "Getting started",
        "paragraphs": [
          "Open A-Train III and import your a-train.zip in the launcher. All three required Macintosh disks are verified and the game resources are reconstructed in Application Support. Choose Play, then select a scenario that suits your experience.",
          "Start by surveying the landscape and the capital available. Seek two towns with enough space for stations and a continuous railway. Keep a cash reserve for trains, stations and operating costs.",
          "The game and Construction Set share the imported game data, while their display settings are saved separately."
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "Move around the map",
        "paragraphs": [
          "Use the arrow keys to move the map, or hold the right mouse button and drag the landscape. A right-click without dragging closes the current tool or panel. You can also navigate from the Satellite overview.",
          "Scroll over the map to zoom at the pointer, or use the five zoom levels at the bottom of the toolbar. In modern graphics, the rotation button turns the map through four 90-degree views.",
          "Adjust simulation speed with the dedicated minus and plus buttons. Press P to pause in modern mode. Escape or P resumes a paused game. The map, trains, music and animated scenery stop while paused."
        ],
        "image": "satellite.jpg"
      },
      {
        "title": "Build a railway",
        "paragraphs": [
          "Open the track tool, choose Build and lay connected segments between your planned stations. Straight sections and curves must join in the same orientation. Allow sufficient distance from buildings, watersides and obstacles.",
          "Select a station type and orientation that matches the adjacent track. The preview shows the correct side of the line. Leave room for platforms and for trains to approach and leave.",
          "Inspect the complete line before buying a train. Make sure both end points permit the desired route and that stations really connect to the railway."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Buy and place trains",
        "paragraphs": [
          "Use the rolling stock market to inspect train types and their formations. Choose passenger trains for commuter services and suitable freight trains for transporting building materials. Consider costs and available cash.",
          "Open Place Trains and choose an available train from the numbered registry. Click compatible track, then select the direction using the two arrows. Keep enough free track for the formation.",
          "In modern mode click a moving train and choose Ride along, or select its number in Satellite. The camera follows it across the map. Stop following when you want to navigate freely."
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "Timetables and freight",
        "paragraphs": [
          "Use Schedule Trains to specify station stops and routing. The direction, scheduled arrival and departure behaviour determine where a train travels. Check that trains stop at the intended platforms.",
          "Passenger services connect populated districts. Freight carries materials from factories to places where construction can use them. Check the train's on-board count and the factory's visible storage area when planning deliveries.",
          "Provide track and suitable stations near material-producing and receiving areas. Observe a complete stop, loading and departure cycle before expanding the route."
        ],
        "image": "freight.jpg"
      },
      {
        "title": "Develop towns",
        "paragraphs": [
          "Watch the area around successful stations. Passenger access, construction materials and available land help urban development. Develop the network gradually so services support each new district.",
          "Use the building categories to place appropriate factories, housing, shops, hotels and leisure facilities. Inspect costs before construction and reserve space so future tracks and platforms can fit.",
          "Use the growth and subsidiary reports to see how industries and the city are changing. Consider transport demand and income when deciding on the next branch."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Manage the company and stocks",
        "paragraphs": [
          "With modern graphics and the vertical toolbar, the black strip at the lower left shows the date, time, company assets and cash. Cash pays for new track, trains and development. Asset value includes your holdings. The balance sheet and other reports display income, expenses and taxes.",
          "Review the railway's operating finances before committing to expensive projects. Use the bank's loan options only if the expected revenue can support the cost. Keep liquid funds available for purchases.",
          "The stock market operates during its displayed business hours. Select a company, review the chart and transaction fee, enter a quantity and confirm only when funds are sufficient. All 24 company names use real counterparts, including IBM and Toyota. Prices are simulated."
        ],
        "image": "stocks.jpg"
      },
      {
        "title": "Property and demolition",
        "paragraphs": [
          "In modern graphics, click the property button next to the bulldozer to highlight company-owned land and facilities in translucent green. Toggle the plot boundaries in Preferences if useful.",
          "Select the bulldozer to remove eligible company-owned track, stations, buildings or plots without opening the individual construction tool. It can take your active train off the railway and return it to the depot.",
          "Check what is highlighted before demolishing. Removal has financial and network consequences, so use the tool carefully near routes that are still in service."
        ],
        "image": "property.jpg"
      },
      {
        "title": "The modern landscape and soundtrack",
        "paragraphs": [
          "Switch graphics independently of music in Preferences. The modern set includes detailed infrastructure, connected fields, marked storage yards and new interface artwork. The original graphics retain matching classic zoom and speed buttons.",
          "At night, illuminated windows cast warm light onto the ground. Train headlights follow movement and direction, rear lights glow red and platforms light up. Ducks, cattle, birds, aircraft, helicopters, ripples and fountains animate the world.",
          "Use the modern soundtrack for the AI-generated seasonal themes, short musical cues and holiday tracks, or select the original soundtrack. Music and graphics can be combined independently."
        ],
        "image": "night.jpg"
      },
      {
        "title": "Display, language and help",
        "paragraphs": [
          "With modern graphics, click the gear beside the speed plus button. With classic graphics, choose Options → Preferences.",
          "Open Preferences to select window resolution, full screen, smooth zoom, train motion and toolbar or panel size. The native macOS menu follows the host language. The game language can be selected independently from Language or Preferences.",
          "Select “Toolbar at bottom” in Preferences to fix the two rows of tools across the full width of the window. Clear it to restore the movable vertical toolbar. The date, time and cash appear on the right of the bottom toolbar. The balances in the menu bar are hidden.",
          "Move the pointer to the top edge of the game window or press Tab to show the menu. Clear “Auto-hide menu” in Preferences to keep it visible.",
          "Clear “Railway cursor” in Preferences to use the macOS pointer.",
          "Enable “Scroll at map edges” to pan by resting the pointer near an edge of the visible map. On Retina displays, both pointers scale with the information windows.",
          "Open the Help menu to read this illustrated guide, search for topics and switch its language. Zoom with the minus and plus buttons or Command-minus/Command-equals; click the percentage or press Command-0 to reset.",
          "If your own prepared OCR manuals are available locally, open them from Help. The original PDF manuals and addenda can be imported from your Macintosh ZIP. They remain in your personal Application Support folder."
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "Save and edit scenarios",
        "paragraphs": [
          "Save your progress regularly from File, preferably in a folder outside the generated GameData directory. Give different scenarios clear names and keep a backup of important saves.",
          "Open Construction Set from the game File menu or directly from the launcher. Opening the editor while your game is running automatically pauses the game. Return to the game and resume when ready.",
          "The application can be updated independently of your imported disks and saved data. When moving the game to another Mac, import your own Macintosh archive there and copy your personal saves."
        ],
        "image": "construction-set.jpg"
      }
    ],
    "editor": [
      {
        "title": "Start a new map",
        "paragraphs": [
          "Choose Construction Set in the launcher or from the running game. The game is paused automatically. The editor uses a separate window and its own display and language settings.",
          "In modern graphics choose the blank landscape for a new scenario, or choose one of the six example maps. You can use those as a starting point for your own modifications.",
          "Save a backup before altering an existing scenario. Start with a simple region with space for towns, factories, stations and railway connections."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Terrain and water",
        "paragraphs": [
          "Use the mountain and terrain tools to form land features. The modern preview indicates which brush is being used. Choose the appropriate size, then click the map.",
          "Use the water tool for rivers, islands and lakes. Place water and land consistently so the coastlines and river sections connect. Build a bridge where a railway crosses water.",
          "Use the tile palette to inspect detailed terrain and structural tiles. Review the map at different zoom levels and directions to find misplaced tiles."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Build towns and industry",
        "paragraphs": [
          "Place buildings and factories from the corresponding categories. Consider the space for storage areas, accessible stations and future railway lines. The modern previews match the available orientations.",
          "Use agricultural terrain and pastures to shape rural areas. The modern renderer joins adjacent fields and shows animals and water animation. The airports and harbour tools establish larger transport sites.",
          "Inspect the finished landscape in each orientation and at different zoom levels."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Track, stations and trains",
        "paragraphs": [
          "Lay connected track with curves and straight pieces. Select a station orientation with the platform next to the intended railway. Leave a useful approach at both ends.",
          "Place trains on compatible track and choose their directions when setting a starting scenario. Inspect intersections, station access and track ends so the proposed service can operate.",
          "The editor constructs the starting conditions. Reopen the scenario in the game to test traffic, stops, passengers and material deliveries."
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "Starting capital and clearing",
        "paragraphs": [
          "Set the starting capital and scenario characteristics using the cash tool. Choose a budget suitable for the network that will need to be constructed.",
          "The Clear palette offers categories for removing trains, rails, mountains or the map contents. Read the selected option and confirm only when you intend to remove those objects.",
          "Keep an earlier saved version before using broad clearing operations. You can continue planning from the saved copy if you need to revise the design."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "View, save and test",
        "paragraphs": [
          "Use the same arrow-key or right-button navigation, scroll-wheel zoom and rotation as in the modern game. Resolution, full screen, graphics and language are available in Preferences.",
          "Select “Toolbar at bottom” in Preferences to fix the two rows of tools across the full width of the window. Clear it to restore the movable vertical toolbar.",
          "Clear “Railway cursor” in Preferences to use the macOS pointer.",
          "Enable “Scroll at map edges” to pan by resting the pointer near an edge of the visible map. On Retina displays, both pointers scale with the information windows.",
          "Save your scenario from File to a personal folder outside Application Support's generated GameData cache. Use a distinct filename for each design.",
          "Open the saved map in A-Train III and check the first railway service and starting finances. Return to Construction Set to refine the layout. Use Help to search this guide, change its language and zoom the text."
        ],
        "image": "construction-set.jpg"
      }
    ]
  },
  "DE": {
    "name": "Deutsch",
    "ui": [
      "A-Train III – Handbuch",
      "Construction Set – Handbuch",
      "Handbuch durchsuchen",
      "Startseite",
      "Zurück",
      "Vor",
      "Inhalt",
      "Plane deine Eisenbahn",
      "Gestalte deine eigene Welt",
      "Suchergebnisse",
      "Keine passenden Themen"
    ],
    "game": [
      {
        "title": "Erste Schritte",
        "paragraphs": [
          "Öffne A-Train III und importiere deine a-train.zip im Launcher. Alle drei erforderlichen Macintosh-Disketten werden geprüft und die Spieldaten in Application Support erzeugt. Starte das Spiel und wähle ein geeignetes Szenario.",
          "Verschaffe dir zunächst einen Überblick über Landschaft und verfügbares Kapital. Suche zwei Orte mit Platz für Bahnhöfe und eine durchgehende Bahnstrecke. Halte Bargeld für Züge, Bahnhöfe und Betriebskosten zurück.",
          "Spiel und Construction Set verwenden dieselben importierten Daten, speichern ihre Anzeigeeinstellungen jedoch getrennt."
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "Auf der Karte bewegen",
        "paragraphs": [
          "Bewege die Karte mit den Pfeiltasten oder halte die rechte Maustaste gedrückt und ziehe die Landschaft. Ein Rechtsklick ohne Ziehen schließt das aktuelle Werkzeug oder Fenster. Über den Satelliten kannst du ebenfalls navigieren.",
          "Zoome mit dem Scrollrad am Mauszeiger oder mit den fünf Zoomstufen in der Werkzeugleiste. In der modernen Grafik dreht die Schaltfläche die Karte in vier Ansichten um jeweils 90 Grad.",
          "Regle das Spieltempo mit den Minus- und Plus-Schaltflächen. Drücke in der modernen Grafik P für die Pause. P oder Esc setzt das Spiel fort. Während der Pause stehen Karte, Züge, Musik und Animationen still."
        ],
        "image": "satellite.jpg"
      },
      {
        "title": "Eine Bahnstrecke bauen",
        "paragraphs": [
          "Öffne das Gleiswerkzeug, wähle Bauen und verbinde die geplanten Bahnhöfe durch zusammenhängende Gleise. Geraden und Kurven müssen in passender Richtung aneinander anschließen. Plane ausreichend Abstand zu Gebäuden, Ufern und Hindernissen ein.",
          "Wähle einen Bahnhofstyp und eine Ausrichtung, die zum benachbarten Gleis passen. Die Vorschau zeigt die Bahnsteigseite. Lasse genügend Platz für den Bahnsteig und ankommende sowie abfahrende Züge.",
          "Prüfe die gesamte Strecke, bevor du einen Zug kaufst. Beide Enden müssen die gewünschte Fahrt ermöglichen und die Bahnhöfe müssen tatsächlich an der Strecke liegen."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Züge kaufen und einsetzen",
        "paragraphs": [
          "Im Fahrzeugmarkt kannst du Zugtypen und ihre Formationen vergleichen. Personenwagen sind für Pendlerstrecken geeignet, Güterzüge transportieren Baumaterial. Beachte Kosten und verfügbares Bargeld.",
          "Öffne Züge setzen und wähle einen freien Zug aus dem nummerierten Verzeichnis. Klicke auf ein passendes Gleis und wähle mit den beiden Pfeilen die Fahrtrichtung. Halte genügend Strecke für die gesamte Formation frei.",
          "Klicke in der modernen Grafik auf einen fahrenden Zug und wähle Mitfahren. Alternativ wählst du seine Nummer im Satellitenfenster. Die Kamera folgt dem Zug über die Karte, bis du die Verfolgung beendest."
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "Fahrpläne und Güterverkehr",
        "paragraphs": [
          "Über die Fahrplanfunktion bestimmst du Halte und Fahrwege. Fahrtrichtung, Fahrplan und Abfahrtsverhalten bestimmen die Route. Prüfe, ob die Züge an den vorgesehenen Bahnsteigen halten.",
          "Personenzüge verbinden bewohnte Gebiete. Güterzüge bringen Baumaterial von Fabriken dorthin, wo es für die Bebauung gebraucht wird. Beachte die Ladungsanzeige am Zug und die sichtbar belegten Fabriklager.",
          "Lege geeignete Bahnhöfe und Gleise in der Nähe von Erzeugern und Abnehmern an. Beobachte einen vollständigen Ablauf aus Halt, Beladung und Abfahrt, bevor du die Strecke ausbaust."
        ],
        "image": "freight.jpg"
      },
      {
        "title": "Städte entwickeln",
        "paragraphs": [
          "Beobachte das Umfeld erfolgreicher Bahnhöfe. Fahrgastanbindung, Baumaterial und freie Grundstücke fördern die Stadtentwicklung. Erweitere das Netz schrittweise, damit neue Stadtteile erreichbar bleiben.",
          "Baue über die passenden Kategorien Fabriken, Wohnhäuser, Geschäfte, Hotels und Freizeitanlagen. Vergleiche die Kosten vor dem Bau und halte Raum für spätere Gleise und Bahnsteige frei.",
          "Wachstums- und Beteiligungsberichte helfen dir, die Entwicklung von Industrie und Stadt zu beurteilen. Berücksichtige Fahrgastnachfrage und Einnahmen, wenn du eine weitere Linie planst."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Unternehmensfinanzen und Aktien",
        "paragraphs": [
          "Bei moderner Grafik und senkrechter Werkzeugleiste zeigt die schwarze Leiste unten links Datum, Uhrzeit, Firmenvermögen und Bargeld. Das Bargeld bezahlt neue Gleise, Züge und Bauvorhaben. Das Vermögen umfasst deinen Besitz. Bilanz und weitere Berichte zeigen Einnahmen, Ausgaben und Steuern.",
          "Prüfe die Betriebsergebnisse der Eisenbahn, bevor du teure Vorhaben beginnst. Nutze Bankkredite nur, wenn erwartete Einnahmen die Kosten tragen können. Halte genügend liquide Mittel bereit.",
          "Die Börse ist zu den angezeigten Geschäftszeiten geöffnet. Wähle eine Firma, prüfe Chart und Gebühr, gib eine Anzahl ein und bestätige bei ausreichendem Bargeld. Alle 24 Aktiennamen entsprechen realen Unternehmen, etwa IBM und Toyota. Die Kurse werden simuliert."
        ],
        "image": "stocks.jpg"
      },
      {
        "title": "Eigentum und Abriss",
        "paragraphs": [
          "Klicke in der modernen Grafik auf den Eigentumsschalter neben dem Bulldozer. Eigene Grundstücke und Anlagen werden transparent grün hervorgehoben. Grundstücksgrenzen kannst du in den Voreinstellungen umschalten.",
          "Mit dem Bulldozer entfernst du geeignete eigene Gleise, Bahnhöfe, Gebäude oder Grundstücke, ohne die jeweilige Baukategorie aufrufen zu müssen. Er kann auch einen aktiven Zug von den Gleisen ins Depot zurückholen.",
          "Prüfe vor dem Abriss, welches Objekt markiert ist. Entfernen hat finanzielle Folgen und kann laufende Strecken unterbrechen."
        ],
        "image": "property.jpg"
      },
      {
        "title": "Moderne Landschaft und Musik",
        "paragraphs": [
          "Wechsle die Grafik unabhängig von der Musik. Das moderne Grafikset bietet detaillierte Anlagen, zusammenhängende Felder, markierte Lagerflächen und neue Bedienoberflächen. In der Originalgrafik passen Zoom- und Temporegler zur klassischen Werkzeugleiste.",
          "Bei Nacht werfen erleuchtete Gebäudefenster Licht auf den Boden. Zuglichtkegel folgen Bewegung und Richtung; rote Rücklichter und Bahnsteiglampen ergänzen das Bild. Enten, Weidetiere, Vögel, Flugzeuge, Hubschrauber, Wasserwellen und Springbrunnen beleben die Landschaft.",
          "Wähle in den Voreinstellungen die KI-generierten modernen Jahreszeitenstücke, Signale und Weihnachtslieder oder die ursprüngliche Musik. Grafik und Musik lassen sich frei kombinieren."
        ],
        "image": "night.jpg"
      },
      {
        "title": "Anzeige, Sprache und Hilfe",
        "paragraphs": [
          "Klicke bei moderner Grafik auf das Zahnrad neben dem Tempo-Plus. Bei klassischer Grafik wählst du Spiel-Optionen → Voreinstellungen.",
          "In den Einstellungen stellst du Fensterauflösung, Vollbild, weiche Zoom-Skalierung, Zugbewegung sowie Fenster- und Werkzeugleistengröße ein. Das native macOS-Menü folgt der Host-Sprache. Die Spielsprache kannst du unabhängig davon im Sprachmenü oder in den Einstellungen wählen.",
          "Aktiviere in den Voreinstellungen „Werkzeugleiste unten“. Die Leiste sitzt dann fest am unteren Fensterrand und nutzt die ganze Breite. Schalte die Option aus, um die verschiebbare senkrechte Leiste wiederherzustellen. Datum, Uhrzeit und Bargeld stehen rechts in der unteren Leiste. Die Finanzanzeige in der Menüleiste wird ausgeblendet.",
          "Bewege den Zeiger an den oberen Rand des Spielfensters oder drücke Tab, um das Menü einzublenden. In den Einstellungen kannst du „Menü autom. ausblenden“ ausschalten.",
          "Schalte „Gleis-Mauszeiger“ in den Einstellungen aus, um den macOS-Zeiger zu verwenden.",
          "Aktiviere „Am Kartenrand scrollen“ und halte den Zeiger kurz an den Rand der sichtbaren Karte. Auf Retina-Displays wachsen beide Mauszeiger mit den Infofenstern.",
          "Öffne die Hilfe, um dieses bebilderte Handbuch zu lesen und Themen zu suchen. Zoome mit Minus und Plus oder mit Befehl-Minus/Befehl-Gleichzeichen. Die Prozentanzeige beziehungsweise Befehl-0 setzt den Zoom zurück.",
          "Wenn lokal aufbereitete OCR-Handbücher vorhanden sind, kannst du sie in der Hilfe öffnen. Original-PDFs und Nachträge werden bei Bedarf aus deiner Macintosh-ZIP in Application Support übernommen."
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "Speichern und Karten bearbeiten",
        "paragraphs": [
          "Speichere deinen Fortschritt regelmäßig über Datei, am besten in einem eigenen Ordner außerhalb der automatisch erzeugten GameData-Dateien. Verwende eindeutige Namen und sichere wichtige Spielstände zusätzlich.",
          "Öffne das Construction Set über das Datei-Menü des Spiels oder den Launcher. Beim Öffnen des Editors wird das laufende Spiel automatisch pausiert. Setze das Spiel erst fort, wenn du wieder bereit bist.",
          "Die App kann unabhängig von deinen importierten Disketten und Spielständen aktualisiert werden. Auf einem anderen Mac importierst du deine eigene Macintosh-ZIP und kopierst deine persönlichen Spielstände."
        ],
        "image": "construction-set.jpg"
      }
    ],
    "editor": [
      {
        "title": "Eine neue Karte beginnen",
        "paragraphs": [
          "Starte das Construction Set im Launcher oder aus dem laufenden Spiel. Das Spiel pausiert automatisch. Der Editor hat ein eigenes Fenster und eigene Anzeige- und Spracheinstellungen.",
          "Wähle im modernen Modus die leere Landschaft für ein neues Szenario oder eine der sechs Beispielkarten. Benutze sie als Ausgangspunkt für eigene Änderungen.",
          "Lege vor dem Bearbeiten einer vorhandenen Karte eine Sicherung an. Plane Platz für Ortschaften, Industrie, Bahnhöfe und Verbindungen ein."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Gelände und Gewässer",
        "paragraphs": [
          "Forme die Landschaft mit den Berg- und Geländewerkzeugen. Die moderne Vorschau zeigt den gewählten Pinsel. Wähle eine passende Größe und klicke auf die Karte.",
          "Verwende das Gewässerwerkzeug für Flüsse, Inseln und Seen. Setze Wasser und Land zusammenhängend, sodass Ufer und Flussläufe sinnvoll verlaufen. Verwende eine Brücke an Gleisüberquerungen.",
          "Mit der Kachelpalette kannst du einzelne Gelände- und Strukturkacheln prüfen und bearbeiten. Kontrolliere die Karte mit verschiedenen Zoomstufen und Ansichten."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Städte und Industrie anlegen",
        "paragraphs": [
          "Platziere Gebäude und Fabriken mit den passenden Werkzeugen. Plane Platz für Lagerbereiche, erreichbare Bahnhöfe und künftige Bahnstrecken ein. Die modernen Vorschaubilder zeigen die Bauausrichtung.",
          "Gestalte ländliche Regionen mit Feldern und Weiden. Die moderne Grafik verbindet benachbarte Flächen und belebt sie mit Tier- und Wasseranimationen. Flughäfen und Seehäfen ergänzen große Verkehrsanlagen.",
          "Prüfe die fertige Landschaft aus verschiedenen Richtungen und Zoomstufen."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Gleise, Bahnhöfe und Züge",
        "paragraphs": [
          "Verlege zusammenhängende Gleise mit Geraden und Kurven. Wähle eine Bahnhofsausrichtung, bei der der Bahnsteig am geplanten Gleis liegt. Lasse an den Enden ausreichend Zufahrt frei.",
          "Platziere für ein Startszenario Züge auf geeigneten Gleisen und bestimme ihre Fahrtrichtung. Kontrolliere die Streckenverbindungen, Bahnhöfe und Gleisenden.",
          "Der Editor definiert die Ausgangslage des Spiels. Öffne das Szenario anschließend im Spiel und beobachte den Verkehr, Halte, Fahrgäste und Materiallieferungen."
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "Startkapital und Löschen",
        "paragraphs": [
          "Stelle das Startkapital und die Szenarioeigenschaften über das Geldwerkzeug ein. Wähle ein Budget, das zum geplanten Bahnnetz passt.",
          "Mit der Löschpalette entfernst du nach Kategorie Züge, Gleise, Berge oder Karteninhalte. Lies die gewählte Option und bestätige nur, wenn diese Objekte wirklich entfernt werden sollen.",
          "Speichere vor größeren Löschvorgängen eine frühere Fassung deiner Karte. So kannst du sie wieder als Ausgangspunkt verwenden."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Anzeige, Speichern und Testen",
        "paragraphs": [
          "Nutze die Pfeiltasten oder die rechte Maustaste zum Verschieben, das Scrollrad zum Zoomen und die Drehfunktion. Auflösung, Vollbild, Grafik und Sprache stehen in beiden Grafikmodi unter Spiel-Optionen → Voreinstellungen zur Verfügung.",
          "Aktiviere in den Voreinstellungen „Werkzeugleiste unten“. Die Leiste sitzt dann fest am unteren Fensterrand und nutzt die ganze Breite. Schalte die Option aus, um die verschiebbare senkrechte Leiste wiederherzustellen.",
          "Schalte „Gleis-Mauszeiger“ in den Einstellungen aus, um den macOS-Zeiger zu verwenden.",
          "Aktiviere „Am Kartenrand scrollen“ und halte den Zeiger kurz an den Rand der sichtbaren Karte. Auf Retina-Displays wachsen beide Mauszeiger mit den Infofenstern.",
          "Speichere eigene Szenarios über Datei in einem persönlichen Ordner außerhalb des erzeugten GameData-Verzeichnisses. Gib jedem Entwurf einen eigenen Namen.",
          "Öffne die gespeicherte Karte in A-Train III und prüfe erste Zugfahrten und Finanzen. Überarbeite die Karte bei Bedarf im Editor. In der Hilfe kannst du suchen, die Sprache wechseln und die Texte vergrößern."
        ],
        "image": "construction-set.jpg"
      }
    ]
  },
  "FR": {
    "name": "Français",
    "ui": [
      "Guide A-Train III",
      "Guide Construction Set",
      "Rechercher dans le guide",
      "Accueil",
      "Retour",
      "Suivant",
      "Sommaire",
      "Planifiez votre réseau ferroviaire",
      "Créez votre monde",
      "Résultats de recherche",
      "Aucun sujet correspondant"
    ],
    "game": [
      {
        "title": "Premiers pas",
        "paragraphs": [
          "Ouvrez A-Train III et importez votre a-train.zip dans le lanceur. Les trois disquettes Macintosh requises sont vérifiées et leurs ressources préparées dans Application Support. Lancez le jeu et choisissez un scénario adapté.",
          "Observez le paysage et votre capital. Repérez deux villes disposant de place pour des gares et une voie continue. Conservez des liquidités pour les trains, les gares et les coûts d’exploitation.",
          "Le jeu et Construction Set utilisent les mêmes données importées, avec des réglages d’affichage indépendants."
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "Naviguer sur la carte",
        "paragraphs": [
          "Déplacez la carte avec les touches fléchées ou faites glisser le terrain en maintenant le bouton droit de la souris. Un clic droit sans mouvement ferme l’outil ou le panneau actif. Le satellite permet aussi de se déplacer.",
          "Faites défiler la molette au-dessus de la carte pour zoomer autour du pointeur, ou utilisez les cinq niveaux de la barre d’outils. En mode moderne, le bouton de rotation offre quatre orientations par quarts de tour.",
          "Ajustez la vitesse avec les boutons moins et plus. P met le jeu en pause avec les graphismes modernes. P ou Échap reprend la simulation. Les trains, la musique et les animations sont suspendus."
        ],
        "image": "satellite.jpg"
      },
      {
        "title": "Construire une ligne",
        "paragraphs": [
          "Ouvrez l’outil de voie, choisissez Construire et reliez les gares prévues par des segments continus. Les lignes droites et les courbes doivent se raccorder dans la bonne orientation. Prévoyez de l’espace près des bâtiments et des rives.",
          "Choisissez un type de gare et une orientation compatibles avec la voie voisine. L’aperçu indique le côté du quai. Laissez de la place aux quais et aux mouvements des trains.",
          "Vérifiez la ligne entière avant d’acheter un train. Les extrémités doivent autoriser le trajet prévu, et les gares doivent effectivement desservir la voie."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Acheter et placer les trains",
        "paragraphs": [
          "Consultez les caractéristiques et les formations au marché des trains. Les trains de voyageurs desservent les quartiers habités et les trains de marchandises transportent les matériaux. Tenez compte du prix et des liquidités.",
          "Ouvrez Placer les trains, sélectionnez un train disponible dans le registre numéroté, cliquez sur une voie compatible et choisissez le sens à l’aide des flèches. Prévoyez assez de place pour toute la formation.",
          "En mode moderne, cliquez sur un train en mouvement et choisissez de le suivre, ou sélectionnez son numéro dans Satellite. La caméra suit le train jusqu’à ce que vous arrêtiez le suivi."
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "Horaires et fret",
        "paragraphs": [
          "Utilisez la fonction d’horaires pour définir les arrêts et itinéraires. Le sens, les arrêts programmés et le comportement de départ déterminent le service. Vérifiez que le train dessert le quai prévu.",
          "Les voyageurs relient les quartiers peuplés. Le fret transporte les matériaux des usines vers les zones de construction. Consultez la quantité à bord et les stocks visibles à l’usine.",
          "Prévoyez une voie et une gare près des zones productrices et destinataires. Observez un arrêt complet, le chargement puis le départ avant de prolonger la ligne."
        ],
        "image": "freight.jpg"
      },
      {
        "title": "Développer les villes",
        "paragraphs": [
          "Observez les environs des gares bien desservies. L’accès des voyageurs, les matériaux et les terrains disponibles soutiennent le développement urbain. Étendez progressivement votre réseau.",
          "Les catégories de construction permettent de placer usines, logements, commerces, hôtels et équipements de loisirs. Vérifiez les coûts et réservez de l’espace aux futures voies et quais.",
          "Les rapports sur la croissance et les filiales renseignent sur la ville et ses industries. Évaluez la demande et les revenus avant de décider d’une nouvelle branche."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Finances et actions",
        "paragraphs": [
          "Avec les graphismes modernes et la barre verticale, le bandeau noir en bas à gauche affiche la date, l’heure, les actifs et les liquidités. La trésorerie finance les voies, les trains et les constructions. Le bilan et les rapports présentent recettes, dépenses et impôts.",
          "Vérifiez les résultats ferroviaires avant les investissements importants. N’empruntez à la banque que si les revenus attendus permettent de couvrir les coûts. Gardez suffisamment de liquidités.",
          "La bourse est disponible aux heures indiquées. Choisissez une société, examinez le graphique et les frais, saisissez la quantité et confirmez si vos fonds suffisent. Les 24 sociétés portent des noms réels, dont IBM et Toyota. Les cours restent simulés."
        ],
        "image": "stocks.jpg"
      },
      {
        "title": "Propriétés et démolition",
        "paragraphs": [
          "En graphismes modernes, le bouton des propriétés près du bulldozer colore en vert translucide les terrains et installations de votre société. Activez les limites des parcelles dans les préférences si nécessaire.",
          "Le bulldozer retire les voies, gares, bâtiments ou terrains admissibles de votre société sans ouvrir chaque catégorie. Il peut aussi retirer un train actif de la voie et le rendre au dépôt.",
          "Vérifiez l’objet indiqué avant de démolir. Une suppression a des conséquences financières et peut interrompre un service existant."
        ],
        "image": "property.jpg"
      },
      {
        "title": "Paysage et musique modernes",
        "paragraphs": [
          "Changez indépendamment les graphismes et la musique dans les préférences. Le nouveau paysage propose des installations détaillées, des champs continus et des aires de stockage marquées. Les commandes de zoom et vitesse adoptent le style classique lorsque les graphismes d’origine sont choisis.",
          "La nuit, les fenêtres éclairées diffusent leur lumière sur le sol. Les phares des trains suivent leur mouvement, les feux arrière rouges et les lampes de quai éclairent les scènes. Canards, vaches, oiseaux, avions, hélicoptères, ondulations et fontaines animent le paysage.",
          "Choisissez la bande originale ou les nouvelles pièces générées par IA, dont thèmes saisonniers, effets musicaux et chants de Noël. La musique reste indépendante du choix des graphismes."
        ],
        "image": "night.jpg"
      },
      {
        "title": "Affichage, langue et aide",
        "paragraphs": [
          "En mode moderne, ouvrez les préférences avec la roue dentée à côté du bouton + de vitesse. En mode classique, utilisez le menu Options.",
          "Dans les préférences, réglez la résolution de fenêtre, le plein écran, le zoom lissé, les animations ferroviaires et la taille des outils. Le menu macOS suit la langue du système, tandis que celle du jeu se règle indépendamment.",
          "Dans les préférences, cochez « Barre en bas » pour fixer les outils sur toute la largeur du bord inférieur. Décochez cette option pour retrouver la barre verticale mobile. La date, l’heure et les liquidités apparaissent à droite de cette barre. Les montants disparaissent de la barre des menus.",
          "Placez le pointeur en haut de la fenêtre de jeu ou appuyez sur Tab pour afficher le menu. Décochez « Masquer le menu auto. » dans les préférences pour le garder visible.",
          "Décochez « Curseur ferroviaire » dans les préférences pour utiliser le pointeur de macOS.",
          "Activez « Défilement aux bords » et laissez le pointeur au bord de la carte visible pour la déplacer. Sur écran Retina, les deux pointeurs suivent la taille des fenêtres.",
          "Ouvrez l’aide pour lire ce guide illustré, rechercher un sujet et changer sa langue. Agrandissez avec les boutons moins et plus ou Commande-moins/Commande-égal. La touche Commande-0 rétablit la taille initiale.",
          "Les manuels OCR que vous avez préparés localement sont accessibles dans Aide. Le ZIP Macintosh peut fournir les manuels PDF et suppléments, conservés dans votre dossier Application Support personnel."
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "Enregistrer et modifier une carte",
        "paragraphs": [
          "Enregistrez régulièrement depuis Fichier, dans un dossier personnel situé hors du cache GameData. Donnez des noms distincts aux scénarios et gardez une sauvegarde de vos parties importantes.",
          "Ouvrez Construction Set depuis Fichier ou le lanceur. Le jeu en cours se met automatiquement en pause lorsque vous ouvrez l’éditeur. Reprenez la partie lorsque vous êtes prêt.",
          "L’application peut être mise à jour indépendamment des disquettes importées et de vos sauvegardes. Sur un autre Mac, importez votre propre archive Macintosh et recopiez vos sauvegardes."
        ],
        "image": "construction-set.jpg"
      }
    ],
    "editor": [
      {
        "title": "Créer une nouvelle carte",
        "paragraphs": [
          "Ouvrez Construction Set depuis le lanceur ou le jeu. La partie en cours se met en pause. L’éditeur utilise une fenêtre et des réglages de langue et d’affichage indépendants.",
          "En mode moderne, choisissez le terrain vierge pour un nouveau scénario ou l’une des six cartes d’exemple. Vous pouvez les adapter à votre propre projet.",
          "Sauvegardez une carte existante avant de la modifier. Prévoyez la place des villes, des usines, des gares et des voies."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Terrain et eau",
        "paragraphs": [
          "Créez des reliefs avec les outils de montagne et de terrain. L’aperçu moderne indique le pinceau choisi. Sélectionnez une taille adaptée et cliquez sur la carte.",
          "Utilisez l’outil d’eau pour les rivières, îles et lacs. Reliez correctement les terrains et les cours d’eau. Prévoyez un pont lorsqu’une voie traverse l’eau.",
          "La palette de tuiles permet d’affiner les terrains et structures. Examinez la carte sous plusieurs orientations et niveaux de zoom."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Créer des villes et industries",
        "paragraphs": [
          "Placez les bâtiments et usines avec leurs outils. Réservez de la place aux dépôts, gares accessibles et connexions futures. Les aperçus modernes présentent les orientations disponibles.",
          "Les cultures et pâturages composent les régions rurales. Les graphismes modernes relient les champs voisins et animent les animaux et l’eau. Les outils de ports et aéroports ajoutent de grandes infrastructures.",
          "Examinez le paysage terminé sous plusieurs angles et niveaux de zoom."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Voies, gares et trains",
        "paragraphs": [
          "Reliez les segments droits et courbes. Orientez chaque gare pour placer son quai à côté de la voie. Gardez une longueur d’approche utile aux deux extrémités.",
          "Pour un scénario initial, placez les trains sur des voies compatibles et choisissez leur sens. Vérifiez les carrefours, accès aux gares et fins de voie.",
          "L’éditeur définit les conditions de départ. Ouvrez ensuite le scénario dans le jeu pour observer les arrêts, voyageurs et livraisons."
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "Capital initial et effacement",
        "paragraphs": [
          "Utilisez l’outil de capital pour définir les fonds de départ et les caractéristiques du scénario. Adaptez le budget au réseau à construire.",
          "La palette d’effacement propose plusieurs catégories, notamment trains, rails, montagnes ou contenu de la carte. Vérifiez l’option avant de confirmer.",
          "Gardez une version enregistrée avant une opération d’effacement étendue. Elle pourra servir de point de départ à une révision."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Affichage, sauvegarde et essais",
        "paragraphs": [
          "Utilisez les flèches, le glisser droit, la molette et la rotation comme dans le jeu moderne. La résolution, le plein écran, les graphismes et la langue figurent dans les préférences.",
          "Dans les préférences, cochez « Barre en bas » pour fixer les outils sur toute la largeur du bord inférieur. Décochez cette option pour retrouver la barre verticale mobile.",
          "Décochez « Curseur ferroviaire » dans les préférences pour utiliser le pointeur de macOS.",
          "Activez « Défilement aux bords » et laissez le pointeur au bord de la carte visible pour la déplacer. Sur écran Retina, les deux pointeurs suivent la taille des fenêtres.",
          "Enregistrez votre scénario depuis Fichier dans un dossier personnel situé hors du cache GameData. Choisissez un nom différent pour chaque version.",
          "Ouvrez la carte dans A-Train III et vérifiez le premier service ferroviaire et les finances initiales. Revenez dans l’éditeur pour affiner le plan. Recherchez des sujets et agrandissez le texte dans l’aide."
        ],
        "image": "construction-set.jpg"
      }
    ]
  },
  "ES": {
    "name": "Español",
    "ui": [
      "Manual de A-Train III",
      "Manual de Construction Set",
      "Buscar en el manual",
      "Inicio",
      "Atrás",
      "Adelante",
      "Contenido",
      "Planifica tu ferrocarril",
      "Crea tu propio mundo",
      "Resultados",
      "No hay temas coincidentes"
    ],
    "game": [
      {
        "title": "Primeros pasos",
        "paragraphs": [
          "Abre A-Train III e importa tu a-train.zip desde el lanzador. Se comprueban los tres discos Macintosh necesarios y se preparan los datos en Application Support. Inicia el juego y selecciona un escenario adecuado.",
          "Explora el paisaje y comprueba el capital disponible. Busca dos poblaciones con espacio suficiente para estaciones y una vía continua. Reserva dinero para trenes, estaciones y gastos de explotación.",
          "El juego y Construction Set comparten los datos importados, con ajustes de pantalla independientes."
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "Moverse por el mapa",
        "paragraphs": [
          "Usa las flechas del teclado o mantén pulsado el botón derecho y arrastra el paisaje. Un clic derecho sin arrastrar cierra el panel o herramienta activos. También puedes desplazarte desde Satélite.",
          "Gira la rueda sobre el mapa para acercar o alejar alrededor del puntero, o usa los cinco niveles de zoom de la barra. En los gráficos modernos, el botón de rotación permite cuatro vistas de 90 grados.",
          "Ajusta la velocidad con los botones menos y más. Pulsa P para pausar en modo moderno. P o Esc reanuda el juego. Los trenes, la música y las animaciones se detienen mientras está en pausa."
        ],
        "image": "satellite.jpg"
      },
      {
        "title": "Construir una línea",
        "paragraphs": [
          "Abre la herramienta de vías, selecciona Construir y conecta las estaciones previstas mediante segmentos continuos. Las rectas y curvas deben encajar en la orientación correcta. Reserva espacio cerca de edificios, costas y obstáculos.",
          "Elige un tipo y orientación de estación compatibles con la vía adyacente. La vista previa muestra el lado del andén. Deja espacio para que los trenes entren y salgan.",
          "Comprueba toda la línea antes de comprar un tren. Sus extremos deben permitir el recorrido deseado y las estaciones deben quedar junto a la vía."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Comprar y colocar trenes",
        "paragraphs": [
          "Consulta los modelos y composiciones en el mercado de trenes. Los trenes de viajeros sirven a las poblaciones; los de mercancías transportan materiales. Valora los costes y el efectivo disponible.",
          "Abre Colocar trenes, selecciona uno disponible en el registro numerado y haz clic en una vía compatible. Elige la dirección con las dos flechas. Deja espacio para toda la composición.",
          "En el modo moderno, haz clic en un tren en movimiento y elige seguirlo, o selecciona su número en Satélite. La cámara lo acompaña por el mapa hasta que detengas el seguimiento."
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "Horarios y mercancías",
        "paragraphs": [
          "Usa la función de horarios para establecer las paradas y rutas. La dirección, las paradas programadas y las salidas determinan el recorrido. Comprueba que cada tren se detiene en el andén previsto.",
          "Los trenes de viajeros conectan barrios poblados. El transporte de mercancías lleva materiales de las fábricas a las zonas de construcción. Consulta la carga a bordo y el almacén visible de la fábrica.",
          "Construye vías y estaciones adecuadas cerca de productores y receptores. Observa una parada completa, la carga y la salida antes de ampliar el recorrido."
        ],
        "image": "freight.jpg"
      },
      {
        "title": "Desarrollo urbano",
        "paragraphs": [
          "Observa las zonas próximas a las estaciones con buen servicio. El acceso de viajeros, los materiales y el suelo disponible favorecen el desarrollo. Amplía la red poco a poco.",
          "Usa las categorías de construcción para colocar fábricas, viviendas, comercios, hoteles y centros de ocio. Revisa el coste y reserva espacio para las futuras vías y andenes.",
          "Los informes de crecimiento y filiales muestran la evolución de la ciudad y la industria. Considera la demanda y los ingresos antes de abrir otra línea."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Finanzas y acciones",
        "paragraphs": [
          "Con gráficos modernos y la barra vertical, la franja negra inferior izquierda muestra fecha, hora, patrimonio y efectivo. El efectivo paga las vías, los trenes y las construcciones. El patrimonio incluye tus bienes. Los informes indican ingresos, gastos e impuestos.",
          "Revisa los resultados del ferrocarril antes de invertir en proyectos costosos. Usa préstamos bancarios solo si los ingresos previstos permiten cubrir su coste. Mantén una reserva de efectivo.",
          "La bolsa abre en el horario indicado. Selecciona una empresa, revisa el gráfico y la comisión, introduce la cantidad y confirma si dispones de fondos. Las 24 empresas tienen nombres reales, incluidos IBM y Toyota. Los precios son simulados."
        ],
        "image": "stocks.jpg"
      },
      {
        "title": "Propiedades y demolición",
        "paragraphs": [
          "En los gráficos modernos, el botón de propiedades junto a la excavadora resalta en verde transparente los bienes de la empresa. Puedes mostrar los límites de las parcelas en Preferencias.",
          "La excavadora permite retirar vías, estaciones, edificios o terrenos propios sin abrir su categoría particular. También puede devolver un tren de la vía al depósito.",
          "Comprueba el objeto marcado antes de demoler. Las retiradas tienen consecuencias económicas y pueden interrumpir servicios existentes."
        ],
        "image": "property.jpg"
      },
      {
        "title": "Paisaje y música modernos",
        "paragraphs": [
          "Cambia los gráficos y la música por separado en Preferencias. El nuevo modo muestra infraestructuras detalladas, campos continuos, almacenes señalizados y nuevos paneles. El modo original conserva botones de zoom y velocidad de aspecto clásico.",
          "Por la noche, las ventanas iluminadas proyectan luz sobre el terreno. Los faros del tren cambian de dirección con su movimiento y las luces traseras y de andén completan la escena. Patos, vacas, aves, aviones, helicópteros, ondulaciones y fuentes animan el paisaje.",
          "Elige las nuevas pistas generadas por IA, incluidos temas estacionales, señales y villancicos, o utiliza la música original. La elección musical es independiente de los gráficos."
        ],
        "image": "night.jpg"
      },
      {
        "title": "Pantalla, idiomas y ayuda",
        "paragraphs": [
          "En modo moderno, abre Preferencias con el engranaje junto al botón + de velocidad. En modo clásico, usa el menú Opciones.",
          "En Preferencias puedes cambiar la resolución, pantalla completa, suavizado del zoom, movimiento de trenes y tamaño de los paneles. El menú de macOS sigue el idioma del sistema. El idioma del juego se selecciona de forma independiente.",
          "Activa «Barra inferior» en Preferencias para fijar las herramientas a lo ancho del borde inferior. Desactívala para recuperar la barra vertical móvil. La fecha, la hora y el efectivo aparecen a la derecha de la barra inferior. Los importes se ocultan en la barra de menús.",
          "Acerca el puntero al borde superior de la ventana del juego o pulsa Tab para mostrar el menú. Desmarca «Ocultar menú autom.» en las preferencias para mantenerlo visible.",
          "Desmarca «Cursor ferroviario» en las preferencias para usar el puntero de macOS.",
          "Activa «Desplazar en los bordes» y mantén el puntero junto al borde visible del mapa para moverlo. En pantallas Retina ambos punteros se ajustan al tamaño de las ventanas.",
          "Abre Ayuda para leer esta guía ilustrada, buscar temas y elegir su idioma. Amplía con menos y más o con Comando-menos/Comando-igual. Pulsa el porcentaje o Comando-0 para restaurar el tamaño.",
          "Si dispones de manuales OCR preparados localmente, puedes abrirlos desde Ayuda. Los PDF y suplementos originales se importan de tu ZIP Macintosh y se conservan en tu carpeta Application Support."
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "Guardar y editar escenarios",
        "paragraphs": [
          "Guarda con frecuencia desde Archivo, preferiblemente en una carpeta personal fuera de GameData. Usa nombres distintos y conserva copias de seguridad de las partidas importantes.",
          "Abre Construction Set desde Archivo o el lanzador. El juego en curso se pausa automáticamente al abrir el editor. Reanuda la partida cuando estés listo.",
          "Puedes actualizar la aplicación sin volver a importar los discos. En otro Mac, importa tu propia copia del archivo Macintosh y copia tus partidas guardadas."
        ],
        "image": "construction-set.jpg"
      }
    ],
    "editor": [
      {
        "title": "Empezar un mapa nuevo",
        "paragraphs": [
          "Abre Construction Set desde el lanzador o el juego. La simulación se pausa automáticamente. El editor utiliza su propia ventana y preferencias de pantalla e idioma.",
          "En modo moderno elige el paisaje vacío para crear un escenario o una de las seis plantillas. Puedes modificar estas últimas como punto de partida.",
          "Guarda una copia antes de cambiar un escenario. Prevé espacio para poblaciones, fábricas, estaciones y conexiones."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Terreno y agua",
        "paragraphs": [
          "Usa las herramientas de montaña y terreno para modelar el paisaje. La vista previa moderna indica el pincel seleccionado. Elige el tamaño y haz clic en el mapa.",
          "La herramienta de agua permite crear ríos, islas y lagos. Conecta el agua y el terreno de forma coherente. Utiliza un puente donde las vías crucen el agua.",
          "La paleta de teselas permite modificar elementos individuales. Revisa el paisaje desde distintos ángulos y niveles de zoom."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Poblaciones e industria",
        "paragraphs": [
          "Coloca edificios y fábricas con las categorías correspondientes. Deja espacio para almacenes, estaciones y futuras vías. Las vistas previas modernas muestran la orientación de construcción.",
          "Usa campos y pastos para crear áreas rurales. Los gráficos modernos conectan campos adyacentes y muestran animales y agua animados. Añade aeropuertos y puertos con sus herramientas.",
          "Inspecciona la región desde las distintas direcciones y niveles de zoom."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Vías, estaciones y trenes",
        "paragraphs": [
          "Conecta las rectas y curvas. Orienta las estaciones para que sus andenes queden junto a la vía prevista. Deja espacio suficiente para la llegada y la salida.",
          "Para un escenario inicial, coloca trenes en vías compatibles y elige su dirección. Comprueba conexiones, accesos a estaciones y finales de vía.",
          "El editor define las condiciones de inicio. Abre el escenario en el juego para probar el tráfico, paradas, viajeros y entregas de material."
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "Capital inicial y borrado",
        "paragraphs": [
          "Configura el capital inicial y las características del escenario mediante la herramienta de dinero. Elige un presupuesto apropiado para la red prevista.",
          "La paleta de borrado permite retirar categorías enteras, entre ellas trenes, vías, montañas o el contenido del mapa. Revisa la opción antes de confirmar.",
          "Conserva una versión anterior antes de efectuar un borrado amplio. Podrás volver a utilizarla para modificar tu diseño."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Vista, guardar y probar",
        "paragraphs": [
          "Usa las flechas, el arrastre derecho, el zoom con la rueda y la rotación como en el juego moderno. La resolución, pantalla completa, gráficos y lengua están en Preferencias.",
          "Activa «Barra inferior» en Preferencias para fijar las herramientas a lo ancho del borde inferior. Desactívala para recuperar la barra vertical móvil.",
          "Desmarca «Cursor ferroviario» en las preferencias para usar el puntero de macOS.",
          "Activa «Desplazar en los bordes» y mantén el puntero junto al borde visible del mapa para moverlo. En pantallas Retina ambos punteros se ajustan al tamaño de las ventanas.",
          "Guarda el escenario desde Archivo en una carpeta personal fuera de GameData. Emplea un nombre distinto para cada diseño.",
          "Abre el mapa guardado en A-Train III. Comprueba el primer servicio y las finanzas iniciales. Vuelve al editor para retocar la región. Ayuda permite buscar, cambiar de lengua y ampliar el texto."
        ],
        "image": "construction-set.jpg"
      }
    ]
  },
  "JA": {
    "name": "日本語",
    "ui": [
      "A-Train III ガイド",
      "コンストラクションセット ガイド",
      "ガイド内を検索",
      "ホーム",
      "戻る",
      "進む",
      "目次",
      "鉄道網を計画する",
      "自分だけの世界を作る",
      "検索結果",
      "一致する項目がありません"
    ],
    "game": [
      {
        "title": "ゲームを始める",
        "paragraphs": [
          "A-Train III のランチャーで自分の a-train.zip を読み込みます。必要な3枚の Macintosh ディスクが検証され、ゲームデータが Application Support に作成されます。プレイを選び、シナリオを開始します。",
          "地形と利用可能な資金を確認します。駅を設置でき、線路で結べる2つの町を探しましょう。車両、駅、運行費用のために現金を残しておきます。",
          "ゲームとコンストラクションセットは同じデータを使いますが、画面や言語の設定は個別に保存されます。"
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "マップの移動と拡大",
        "paragraphs": [
          "矢印キーでマップを移動できます。右マウスボタンを押したままドラッグしても移動できます。ドラッグしない右クリックでツールやパネルを閉じます。衛星マップからも移動できます。",
          "マップ上でホイールを回すと、ポインタの周辺を拡大・縮小できます。ツールバーの5段階のズームも利用できます。モダン表示では回転ボタンで90度ずつ4方向に切り替えられます。",
          "速度のプラスとマイナスで時間の進行を調整します。モダン表示では P で一時停止し、P または Esc で再開します。停止中は列車、音楽、景観アニメーションも停止します。"
        ],
        "image": "satellite.jpg"
      },
      {
        "title": "線路と駅の建設",
        "paragraphs": [
          "線路ツールの建設を選び、計画した駅を連続した線路で結びます。直線と曲線は向きを合わせて接続してください。建物や水辺との間に十分な余裕を取ります。",
          "線路の向きに合う駅の種類と向きを選びます。プレビューでホームの位置を確認し、列車が進入・発車できる場所を確保します。",
          "車両の購入前に路線全体を確認します。終端の線路と駅がつながっており、予定の経路を走れることが大切です。"
        ],
        "image": "day.jpg"
      },
      {
        "title": "車両の購入と配置",
        "paragraphs": [
          "車両市場で形式と編成を確認します。旅客列車は住宅地をつなぎ、貨物列車は建設資材を運びます。価格と手元の現金を比較して選択します。",
          "列車配置を開き、番号付きの一覧から空いている列車を選びます。適合する線路をクリックし、2つの矢印から進行方向を指定します。編成全体の長さに見合う線路を用意します。",
          "モダン表示では走行中の列車をクリックして追従を選べます。衛星マップの列車一覧からも選択できます。カメラは列車に沿って移動し、追従を解除すると自由に地図を操作できます。"
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "ダイヤと貨物輸送",
        "paragraphs": [
          "ダイヤ設定で停車駅と経路を指定します。進行方向、予定の停車、出発動作が運行を決めます。意図したホームで確実に停車することを確かめます。",
          "旅客列車は人口の多い地域を結びます。貨物列車は工場から建設予定地へ資材を運びます。計画時には車両の積載量と工場の見える在庫を確認します。",
          "生産側と受入側の近くに適した駅と線路を整備します。路線を広げる前に、停車、積載、出発までの一連の動作を確認します。"
        ],
        "image": "freight.jpg"
      },
      {
        "title": "都市の発展",
        "paragraphs": [
          "利用されている駅の周辺を観察します。旅客交通、建設資材、利用できる土地が都市の成長を支えます。新しい地区にも交通を提供できるよう段階的に路線を伸ばします。",
          "工場、住宅、商店、ホテル、娯楽施設などを建設ツールから選びます。建設費を確認し、将来の線路やホームの余地を残しておきます。",
          "成長報告や子会社の報告で都市と産業の変化を把握しましょう。需要と収入を見ながら次の支線を計画します。"
        ],
        "image": "day.jpg"
      },
      {
        "title": "会社の資金と株式",
        "paragraphs": [
          "モダン表示でツールバーが縦の場合、左下の黒いバーに日付、時刻、総資産、現金が表示されます。現金は列車や線路、建設に使われます。貸借対照表などの報告で収入、支出、税金を確認できます。",
          "大きな投資の前に鉄道の経営状況を確認します。銀行の借入は、返済を支える収入を見込める場合に検討します。購入のための現金を確保しましょう。",
          "証券市場は表示された営業時間内に利用できます。企業を選び、価格推移と手数料を確認し、数量を入力して資金が十分な場合に確定します。24社の名前は IBM やトヨタなど実在の企業名ですが、株価はゲーム内のものです。"
        ],
        "image": "stocks.jpg"
      },
      {
        "title": "自社の土地と撤去",
        "paragraphs": [
          "モダン表示でブルドーザーの隣にある所有地ボタンを押すと、自社の土地や施設が半透明の緑色で表示されます。必要なら設定で区画境界を切り替えます。",
          "ブルドーザーは個別の建設カテゴリーを開かずに、撤去可能な自社の線路、駅、建物、土地を取り除けます。列車を線路から車庫に戻すこともできます。",
          "撤去前に対象を確認してください。撤去には経営上の影響があり、運行中の路線が途切れることがあります。"
        ],
        "image": "property.jpg"
      },
      {
        "title": "モダンな景観と音楽",
        "paragraphs": [
          "設定でグラフィックと音楽を別々に選べます。モダン表示は細密な建物や線路、連続する農地、見やすい資材置場、新しい操作パネルを備えています。オリジナル表示ではズームと速度のボタンもクラシックな配色になります。",
          "夜には建物の窓の光が地面を照らします。列車のヘッドライトは走行方向に追従し、赤い尾灯やホームの照明も点灯します。カモ、牛、鳥、飛行機、ヘリコプター、水面、噴水が景観を彩ります。",
          "AI で制作された新しい季節曲、短い効果音、クリスマス曲、またはオリジナル音楽を選択できます。どちらのグラフィックとも組み合わせられます。"
        ],
        "image": "night.jpg"
      },
      {
        "title": "表示・言語・ヘルプ",
        "paragraphs": [
          "モダン表示では速度の＋ボタンの横にある歯車から設定を開きます。クラシック表示ではオプションメニューを使います。",
          "どちらのグラフィックモードでも、環境設定で画面解像度、フルスクリーン、ズーム補間、列車の滑らかな動き、パネルの大きさを選択できます。macOS のメニューはシステム言語に従い、ゲームの言語は独立して選べます。",
          "環境設定で「ツールバーを下に表示」を選ぶと、ツールバーがウインドウ下端に横幅いっぱいに固定されます。チェックを外すと、移動できる縦型のツールバーに戻ります。日付、時刻、現金は下部のツールバーの右側に表示され、メニューバーの金額表示は消えます。",
          "ゲーム画面の上端にポインタを移動するか、Tabキーを押すとメニューが表示されます。常に表示するには、設定で「メニューを自動的に隠す」をオフにします。",
          "設定で「線路カーソル」をオフにすると、macOSのポインタに戻ります。",
          "「画面端でスクロール」をオンにして、地図の端にポインタを置くと地図が移動します。Retina画面では両方のポインタが情報ウインドウに合わせて拡大します。",
          "ヘルプからこの図入りガイドを開き、検索や言語の切替を行えます。マイナスとプラスで拡大縮小し、Command とマイナス・イコールも利用できます。Command-0 で元の大きさに戻ります。",
          "ローカルに準備済みの OCR マニュアルがある場合はヘルプから開けます。元の PDF と補足資料は自分の Macintosh ZIP から取り込み、個人の Application Support に保存できます。"
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "保存とシナリオ編集",
        "paragraphs": [
          "ファイルメニューで進行状況を定期的に保存します。自動生成される GameData の外側に個人用フォルダを作り、シナリオごとに名前を付け、重要なデータのバックアップを残しましょう。",
          "ゲームのファイルメニューまたはランチャーからコンストラクションセットを開きます。ゲーム中にエディタを起動すると自動的に一時停止します。戻ってから必要に応じて再開します。",
          "アプリを更新しても取り込んだディスクやセーブデータを引き続き利用できます。別の Mac では自分の Macintosh ZIP を読み込み、個人のセーブデータを移してください。"
        ],
        "image": "construction-set.jpg"
      }
    ],
    "editor": [
      {
        "title": "新しいマップを作る",
        "paragraphs": [
          "ランチャーまたはゲームからコンストラクションセットを開きます。実行中のゲームは自動的に一時停止します。エディタには専用のウインドウと表示・言語設定があります。",
          "モダン表示では空の草地から新しいシナリオを始めたり、6つのサンプルマップを編集したりできます。町、工場、駅、線路を建設する場所を計画します。",
          "既存のシナリオを編集する前にはコピーを保存しておきます。"
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "地形と水域",
        "paragraphs": [
          "山や地形のツールで土地の形を整えます。モダンなプレビューを見ながらブラシの大きさを選び、マップをクリックします。",
          "水域ツールで川、島、湖を配置します。陸と水が自然につながるよう配置します。線路が川を渡る場所には橋を使います。",
          "タイルのパレットで個別の地形や構造を変更します。ズームと回転を使って地形を確認します。"
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "町と産業を配置する",
        "paragraphs": [
          "各建設カテゴリーから建物や工場を配置します。資材置場、駅に向かう経路、今後の線路の場所を確保します。プレビューで建物の向きを確認します。",
          "農地や牧草地で郊外を作ります。モダン表示では隣接する農地が連続して描かれ、動物や水面が動きます。空港や港のツールで大規模な交通施設を設けます。",
          "完成後は別の方向やズームでも景観を確認します。"
        ],
        "image": "day.jpg"
      },
      {
        "title": "線路・駅・列車",
        "paragraphs": [
          "直線と曲線をつないで線路を敷きます。ホームが予定の線路の隣に来る向きの駅を選び、両端に進入経路を残します。",
          "開始時の列車を適した線路に配置し、進行方向を選びます。線路の接続、駅への進入、終端を確認します。",
          "エディタで開始時の状態を決めます。保存したマップをゲームで開いて運行、停車、旅客、資材輸送をテストします。"
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "開始資金と消去",
        "paragraphs": [
          "資金ツールで開始資金とシナリオの条件を設定します。これから建設する路線に適した予算を選びます。",
          "消去パレットでは列車、線路、山、マップの内容などをカテゴリーごとに削除できます。選択した項目を確認してから実行します。",
          "広い範囲の消去前に以前のマップを保存しておきます。必要な場合は保存版を使って再設計できます。"
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "表示・保存・テスト",
        "paragraphs": [
          "矢印キー、右ドラッグ、ホイールズーム、回転でマップを操作します。どちらのグラフィックモードでも、環境設定から解像度、全画面、グラフィック、言語を選べます。",
          "環境設定で「ツールバーを下に表示」を選ぶと、ツールバーがウインドウ下端に横幅いっぱいに固定されます。チェックを外すと、移動できる縦型のツールバーに戻ります。",
          "設定で「線路カーソル」をオフにすると、macOSのポインタに戻ります。",
          "「画面端でスクロール」をオンにして、地図の端にポインタを置くと地図が移動します。Retina画面では両方のポインタが情報ウインドウに合わせて拡大します。",
          "ファイルメニューから個人用フォルダにシナリオを保存します。生成された GameData とは別の場所を選び、設計ごとに異なる名前を付けます。",
          "保存したマップを A-Train III で開き、最初の運行と資金を確認します。必要に応じてエディタへ戻ります。ヘルプでは検索、言語切替、テキストのズームが利用できます。"
        ],
        "image": "construction-set.jpg"
      }
    ]
  },
  "ZH": {
    "name": "简体中文",
    "ui": [
      "A-Train III 游戏指南",
      "地图编辑器指南",
      "搜索指南",
      "首页",
      "后退",
      "前进",
      "目录",
      "规划你的铁路网络",
      "打造自己的世界",
      "搜索结果",
      "没有匹配的主题"
    ],
    "game": [
      {
        "title": "开始游戏",
        "paragraphs": [
          "在 A-Train III 启动器中导入你自己的 a-train.zip。程序会验证三张必需的 Macintosh 磁盘，并在 Application Support 中重建游戏数据。点击开始游戏并选择合适的剧本。",
          "先了解地形和可用资金。寻找有足够空间建设车站并可连接连续铁路的两座城镇。预留现金用于购买列车、建设车站和日常运营。",
          "游戏与地图编辑器使用同一份已导入的数据，但分别保存显示和语言设置。"
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "浏览地图",
        "paragraphs": [
          "使用键盘方向键移动地图，也可以按住鼠标右键拖动地面。单击右键而不拖动可关闭当前工具或面板。卫星地图也能用于导航。",
          "在地图上滚动鼠标滚轮可围绕指针缩放，也可使用工具栏的五档缩放。现代画面中的旋转按钮每次转动90度，共有四个观察方向。",
          "使用速度加减按钮调整模拟速度。现代模式按 P 暂停，按 P 或 Esc 继续。暂停期间列车、音乐和景观动画均停止。"
        ],
        "image": "satellite.jpg"
      },
      {
        "title": "建设铁路",
        "paragraphs": [
          "打开轨道工具，选择建设，用连续轨道连接计划中的车站。直线与弯道必须正确衔接。在建筑、水岸和障碍物旁留出足够空间。",
          "选择适合邻近轨道方向的车站类型和朝向。预览显示站台位置。给站台以及列车进出留出空间。",
          "购买列车之前检查整条线路，确认终点能够满足预定路线，车站确实位于铁路旁。"
        ],
        "image": "day.jpg"
      },
      {
        "title": "购买和放置列车",
        "paragraphs": [
          "在车辆市场查看各种车型及其编组。客运列车连接居民区，合适的货运列车负责运送建筑材料。比较成本与手头现金。",
          "打开列车放置工具，从编号列表中选择可用列车。点击适合的铁轨，然后通过两个箭头选择行驶方向。确保有容纳整个编组的轨道。",
          "在现代模式中直接点击运行中的列车并选择跟随，也可从卫星列车列表选择编号。镜头将随列车移动，停止跟随后可以自由浏览地图。"
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "时刻表与货运",
        "paragraphs": [
          "通过时刻表定义车站停靠和行驶路线。行驶方向、计划停靠和发车方式决定列车的运行。检查列车是否停在预期的站台。",
          "客运服务连接人口集中的地区；货运将材料从工厂运往需要建设的地方。规划运输时注意车载数量以及工厂可见的仓储情况。",
          "在材料生产和接收区域附近布置合适的铁路与车站。扩建之前观察一次完整的停车、装货和发车过程。"
        ],
        "image": "freight.jpg"
      },
      {
        "title": "城市发展",
        "paragraphs": [
          "观察运营良好的车站周围。旅客交通、建筑材料和可用土地有助于城市发展。逐步扩展网络，使新增地区得到服务。",
          "通过建设类别放置工厂、住宅、商店、酒店和娱乐设施。建造前查看成本，并为未来的轨道和站台保留空间。",
          "通过增长报告和子公司报告了解城市及产业变化。规划下一条支线时考虑需求与收入。"
        ],
        "image": "day.jpg"
      },
      {
        "title": "公司财务与股票",
        "paragraphs": [
          "使用现代画面和竖向工具栏时，左下角的黑色状态栏会显示日期、时间、公司资产和现金。现金用于购买轨道、列车和建筑。资产包含持有的财产。通过资产负债表和其他报告了解收入、支出与税费。",
          "开始昂贵项目之前检查铁路经营状况。仅在预期收入足以负担成本时考虑银行贷款。为交易与建设保留足够流动资金。",
          "股市按照显示的营业时间开放。选择企业，查看价格图表与手续费，输入数量并在资金充足时确认。24个股票名称均使用真实企业名称，包括 IBM 和丰田。价格由游戏模拟。"
        ],
        "image": "stocks.jpg"
      },
      {
        "title": "所有权与拆除",
        "paragraphs": [
          "在现代画面点击推土机旁的所有权按钮，自有土地和设施会以半透明绿色突出显示。还可在偏好设置中切换地块边界。",
          "使用推土机，无需逐个打开建设类别即可拆除符合条件的自有轨道、车站、建筑或土地。也能够把运行中的列车移出轨道并送回车辆库。",
          "确认标记的对象后再拆除。拆除影响财务，并可能中断正在运营的线路。"
        ],
        "image": "property.jpg"
      },
      {
        "title": "现代景观与音乐",
        "paragraphs": [
          "在偏好设置中独立选择画面和音乐。现代画面包括细致的铁路设施、连续田地、有标记的仓储区域以及重新设计的界面。在原版画面中，缩放和速度按钮也采用经典风格。",
          "夜间点亮的窗户将暖光投射到地面。列车前照灯跟随行驶方向，红色尾灯和站台灯补充夜景。鸭子、奶牛、鸟类、飞机、直升机、水波和喷泉使地图充满活力。",
          "可选择 AI 制作的季节主题、音乐提示、圣诞曲目或原版音乐。音乐与画面可自由组合。"
        ],
        "image": "night.jpg"
      },
      {
        "title": "显示、语言与帮助",
        "paragraphs": [
          "在现代模式下，点击速度加号旁的齿轮打开设置。在经典模式下，使用选项菜单。",
          "两种画面模式均可在偏好设置中选择窗口分辨率、全屏、平滑缩放、列车平滑运动、面板和工具栏大小。macOS 原生菜单使用系统语言；游戏语言可在语言菜单或游戏内偏好设置独立选择。",
          "在偏好设置中勾选“底部工具栏”，工具栏就会固定在窗口底部并占满整个宽度。取消勾选即可恢复可移动的竖向工具栏。日期、时间和现金显示在底部工具栏右侧，菜单栏中的金额随之隐藏。",
          "将指针移到游戏窗口上边缘或按 Tab 键即可显示菜单。在设置中取消勾选“自动隐藏菜单”可让菜单保持可见。",
          "在设置中取消勾选“铁轨光标”即可使用 macOS 指针。",
          "启用“边缘滚动”后，将指针停在可见地图边缘即可移动地图。在视网膜显示屏上，两种指针都会随信息窗口缩放。",
          "通过帮助菜单阅读本图文指南、搜索主题并切换语言。使用减号和加号或 Command-减号、Command-等号缩放。点击百分比或按 Command-0 可恢复原始大小。",
          "如果你在本地存有已整理的 OCR 手册，可以从帮助菜单打开。原版 PDF 手册与补充资料可从自己的 Macintosh ZIP 导入个人 Application Support 文件夹。"
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "保存与编辑剧本",
        "paragraphs": [
          "经常通过文件菜单保存进度，最好存放在自动生成的 GameData 目录之外。为不同剧本使用清晰的名称，并备份重要存档。",
          "从游戏的文件菜单或启动器打开地图编辑器。游戏正在运行时，打开编辑器会自动暂停游戏。准备好后返回游戏继续。",
          "更新应用不需要重新导入磁盘。在另一台 Mac 上导入你自己的 Macintosh 压缩包，再复制个人存档。"
        ],
        "image": "construction-set.jpg"
      }
    ],
    "editor": [
      {
        "title": "创建新地图",
        "paragraphs": [
          "从启动器或游戏打开地图编辑器。当前游戏会自动暂停。编辑器有独立的窗口、显示设置与语言设置。",
          "现代模式可以从空白草地开始创建新剧本，也可以选择六张示例地图作为编辑起点。规划城镇、工厂、车站和连接铁路的空间。",
          "修改已有地图之前先保存备份。"
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "地形与水域",
        "paragraphs": [
          "使用山地与地形工具塑造地貌。现代预览显示选中的画笔。选择合适的大小后点击地图。",
          "使用水域工具创建河流、岛屿和湖泊。保持水域与陆地的连贯性，使河道和岸线正确连接。铁路跨越河流时使用桥梁。",
          "用地块调色板编辑个别地形与结构地块。切换缩放级别和观察方向，检查放置位置。"
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "城镇与产业",
        "paragraphs": [
          "使用各建设类别放置建筑和工厂。预留仓储区、可达车站与未来轨道的空间。通过现代预览选择合适朝向。",
          "利用农田和牧草地塑造乡村地区。现代画面将相邻田地连成整体，并显示动物和水面动画。使用机场和港口工具建设大型交通设施。",
          "从各个方向与不同缩放等级检查完成的景观。"
        ],
        "image": "day.jpg"
      },
      {
        "title": "轨道、车站与列车",
        "paragraphs": [
          "连接直线与曲线轨道。选择站台位于预定轨道旁的车站方向，在两端留出进出空间。",
          "为初始剧本放置列车时选择兼容的轨道并指定方向。检查线路接合、车站进出和轨道终点。",
          "编辑器负责设置初始条件。将保存的剧本在游戏中打开，测试列车运行、停靠、旅客和材料交付。"
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "初始资本与清除",
        "paragraphs": [
          "通过资金工具设置初始资本和剧本条件。根据计划建设的铁路选择合适的预算。",
          "清除工具提供不同类别，包括列车、轨道、山地和地图内容。仔细阅读已选项目，只在确实想删除这些对象时确认。",
          "在进行大范围清除前保存之前的地图版本，以便需要时恢复和调整。"
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "显示、保存与测试",
        "paragraphs": [
          "与现代游戏一样，可使用方向键、右键拖动、滚轮缩放和地图旋转。两种画面模式均可在偏好设置中可调整分辨率、全屏、画面与语言。",
          "在偏好设置中勾选“底部工具栏”，工具栏就会固定在窗口底部并占满整个宽度。取消勾选即可恢复可移动的竖向工具栏。",
          "在设置中取消勾选“铁轨光标”即可使用 macOS 指针。",
          "启用“边缘滚动”后，将指针停在可见地图边缘即可移动地图。在视网膜显示屏上，两种指针都会随信息窗口缩放。",
          "通过文件菜单将自定义剧本保存到 GameData 缓存以外的个人目录，为不同设计使用不同文件名。",
          "在 A-Train III 中打开保存的地图，检查最初的铁路运营和资金情况，然后按需返回编辑器。在帮助中可以搜索主题、切换语言和缩放文字。"
        ],
        "image": "construction-set.jpg"
      }
    ]
  },
  "NL": {
    "name": "Nederlands",
    "ui": [
      "A-Train III-handleiding",
      "Construction Set-handleiding",
      "Zoeken in de handleiding",
      "Start",
      "Terug",
      "Verder",
      "Inhoud",
      "Plan je spoorwegnet",
      "Bouw je eigen wereld",
      "Zoekresultaten",
      "Geen passende onderwerpen"
    ],
    "game": [
      {
        "title": "Aan de slag",
        "paragraphs": [
          "Open A-Train III en importeer je eigen a-train.zip in het startvenster. De drie benodigde Macintosh-schijven worden gecontroleerd en de spelgegevens worden in Application Support aangemaakt. Kies Spelen en selecteer een passend scenario.",
          "Verken het landschap en bekijk het beschikbare kapitaal. Zoek twee plaatsen met voldoende ruimte voor stations en een doorlopende spoorlijn. Houd geld achter de hand voor treinen, stations en bedrijfskosten.",
          "Het spel en Construction Set gebruiken dezelfde geïmporteerde gegevens en bewaren hun scherminstellingen afzonderlijk."
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "Navigeren op de kaart",
        "paragraphs": [
          "Verplaats de kaart met de pijltoetsen of sleep het landschap met de rechtermuisknop ingedrukt. Een rechterklik zonder slepen sluit het actieve gereedschap of paneel. Via Satelliet kun je ook navigeren.",
          "Scroll boven de kaart om rond de aanwijzer in of uit te zoomen, of gebruik de vijf zoomstanden in de werkbalk. In de moderne weergave draait de knop de kaart telkens 90 graden door vier richtingen.",
          "Pas de simulatiesnelheid aan met min en plus. Druk in de moderne modus op P om te pauzeren. P of Esc hervat het spel. Treinen, muziek en landschapanimaties staan stil tijdens de pauze."
        ],
        "image": "satellite.jpg"
      },
      {
        "title": "Een spoorlijn bouwen",
        "paragraphs": [
          "Open het spoorgereedschap, kies Bouwen en verbind de geplande stations met doorlopende segmenten. Rechte stukken en bochten moeten in de juiste richting aansluiten. Laat ruimte bij gebouwen, oevers en obstakels.",
          "Kies een stationstype en oriëntatie die bij het aangrenzende spoor passen. Het voorbeeld toont de perronzijde. Zorg voor ruimte voor aankomst en vertrek.",
          "Controleer het volledige traject voordat je een trein aanschaft. De spooreinden moeten de geplande rit toelaten en de stations moeten echt langs de spoorlijn liggen."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Treinen kopen en plaatsen",
        "paragraphs": [
          "Bekijk de treintypes en samenstellingen op de voertuigenmarkt. Reizigerstreinen verbinden woongebieden; goederentreinen vervoeren bouwmaterialen. Vergelijk de kosten met je beschikbare geld.",
          "Open Treinen plaatsen, kies een beschikbare trein uit het genummerde register en klik op geschikt spoor. Kies de rijrichting met de twee pijlen. Laat genoeg ruimte voor de hele samenstelling.",
          "Klik in de moderne weergave op een rijdende trein en kies Volgen, of selecteer het nummer in Satelliet. De camera volgt de trein over de kaart tot je het volgen stopt."
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "Dienstregelingen en vracht",
        "paragraphs": [
          "Gebruik de dienstregeling om haltes en trajecten in te stellen. Rijrichting, geplande stops en vertrekgedrag bepalen de route. Controleer of treinen bij de gewenste perrons stoppen.",
          "Reizigerstreinen verbinden bevolkte wijken. Vracht vervoert bouwmaterialen van fabrieken naar bouwlocaties. Bekijk de lading aan boord en de zichtbare voorraden op de opslagplaats.",
          "Voorzie geschikte sporen en stations nabij productie- en ontvangstgebieden. Observeer een volledige stop, het laden en het vertrek voordat je de route uitbreidt."
        ],
        "image": "freight.jpg"
      },
      {
        "title": "Steden ontwikkelen",
        "paragraphs": [
          "Bekijk de omgeving van goed gebruikte stations. Bereikbaarheid voor reizigers, bouwmaterialen en beschikbare grond helpen de groei. Breid het netwerk stapsgewijs uit zodat nieuwe wijken bereikbaar blijven.",
          "Gebruik de bouwcategorieën voor fabrieken, woningen, winkels, hotels en recreatiefaciliteiten. Controleer de bouwkosten en houd plaats vrij voor toekomstige sporen en perrons.",
          "Volg groei- en deelnemingsrapporten om ontwikkelingen in de stad te zien. Houd rekening met de vraag en opbrengsten bij het plannen van een volgende zijlijn."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Financiën en aandelen",
        "paragraphs": [
          "Met moderne beelden en de verticale werkbalk toont de zwarte balk linksonder de datum, tijd, het bedrijfsvermogen en het kasgeld. Geld financiert nieuwe sporen, treinen en gebouwen. De balans en overige rapporten tonen inkomsten, uitgaven en belastingen.",
          "Controleer de financiële resultaten van je spoorbedrijf voordat je dure projecten start. Sluit alleen leningen af als de verwachte inkomsten de kosten kunnen dragen. Houd liquide middelen beschikbaar.",
          "De aandelenmarkt is tijdens de aangegeven openingstijden toegankelijk. Kies een bedrijf, bekijk de koersgrafiek en kosten, voer een aantal in en bevestig als je genoeg geld hebt. Alle 24 ondernemingen dragen echte namen zoals IBM en Toyota. Koersen zijn gesimuleerd."
        ],
        "image": "stocks.jpg"
      },
      {
        "title": "Eigendom en sloop",
        "paragraphs": [
          "Klik in de moderne modus op de eigendomsknop naast de bulldozer. Je eigen grond en voorzieningen worden met doorzichtig groen gemarkeerd. Perceelgrenzen kunnen in Voorkeuren worden omgeschakeld.",
          "Gebruik de bulldozer om daarvoor geschikte eigen sporen, stations, gebouwen of percelen te verwijderen zonder de bijbehorende bouwcategorie te openen. Een actieve trein kan van het spoor naar de remise worden teruggebracht.",
          "Controleer het aangegeven object voordat je sloopt. Verwijdering heeft financiële gevolgen en kan bestaande diensten onderbreken."
        ],
        "image": "property.jpg"
      },
      {
        "title": "Moderne omgeving en muziek",
        "paragraphs": [
          "Wissel grafische weergave en muziek onafhankelijk van elkaar in Voorkeuren. De moderne omgeving bevat gedetailleerde voorzieningen, aaneengesloten velden, gemarkeerde opslagplaatsen en nieuwe vensters. Klassieke zoom- en snelheidsknoppen passen bij de oorspronkelijke beelden.",
          "Verlichte ramen werpen 's nachts licht op de grond. Koplampen volgen de richting van de trein, rode achterlichten en perronlampen verlichten de scène. Eenden, koeien, vogels, vliegtuigen, helikopters, watergolven en fonteinen animeren de omgeving.",
          "Kies de nieuwe met AI gemaakte seizoenthema's, korte muziekfragmenten en kerstliederen of de oorspronkelijke muziek. Combineer ze met beide grafische weergaven."
        ],
        "image": "night.jpg"
      },
      {
        "title": "Scherm, taal en hulp",
        "paragraphs": [
          "Klik in de moderne weergave op het tandwiel naast de plus voor de snelheid. Open in de klassieke weergave de voorkeuren via het menu Opties.",
          "Kies in Voorkeuren een resolutie, schermvullende modus, vloeiende zoom, treinbeweging en grootte van panelen of werkbalk. Het macOS-menu volgt de systeemtaal; de speltaal is onafhankelijk instelbaar.",
          "Kies in Voorkeuren ‘Werkbalk onderaan’ om de werkbalk over de volle breedte onderaan vast te zetten. Schakel dit uit om de verplaatsbare verticale werkbalk terug te krijgen. Datum, tijd en kasgeld staan rechts op de onderste werkbalk. De bedragen in de menubalk verdwijnen.",
          "Beweeg de aanwijzer naar de bovenrand van het spelvenster of druk op Tab om het menu te tonen. Schakel ‘Menu autom. verbergen’ uit in de voorkeuren om het zichtbaar te houden.",
          "Schakel ‘Spoorwegcursor’ uit in de voorkeuren voor de macOS-aanwijzer.",
          "Schakel ‘Scrollen aan de rand’ in en houd de aanwijzer bij de rand van de zichtbare kaart om deze te verplaatsen. Op Retina-schermen schalen beide aanwijzers mee met de informatievensters.",
          "Open Help om deze geïllustreerde handleiding te lezen, te zoeken en van taal te wisselen. Vergroot of verklein met de knoppen of Command-min en Command-gelijk. Command-0 herstelt de oorspronkelijke grootte.",
          "Lokaal voorbereide OCR-handleidingen kun je in Help openen. Originele PDF-handleidingen en supplementen kunnen uit je Macintosh-ZIP worden geïmporteerd en blijven in je eigen Application Support-map."
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "Opslaan en scenario's bewerken",
        "paragraphs": [
          "Sla regelmatig op via Bestand, liefst in een persoonlijke map buiten de aangemaakte GameData-map. Geef scenario's duidelijke namen en bewaar een reservekopie van belangrijke spellen.",
          "Open Construction Set vanuit Bestand of de launcher. Als het spel draait, zorgt het openen van de editor automatisch voor een pauze. Hervat het spel wanneer je klaar bent.",
          "Je kunt de app bijwerken zonder de geïmporteerde schijven en opgeslagen spellen opnieuw te maken. Importeer je eigen Macintosh-archief op een andere Mac en kopieer je persoonlijke saves."
        ],
        "image": "construction-set.jpg"
      }
    ],
    "editor": [
      {
        "title": "Een nieuwe kaart beginnen",
        "paragraphs": [
          "Start Construction Set vanuit de launcher of het spel. Het lopende spel pauzeert automatisch. De editor heeft een eigen venster en scherm- en taalinstellingen.",
          "Kies in de moderne weergave een leeg graslandschap voor een nieuw scenario of open een van de zes voorbeelden. Gebruik deze als uitgangspunt voor je eigen ontwerp.",
          "Maak voor het aanpassen van een bestaande kaart een reservekopie. Plan ruimte voor dorpen, fabrieken, stations en spoorverbindingen."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Terrein en water",
        "paragraphs": [
          "Vorm de grond met de berg- en terreingereedschappen. Het moderne voorbeeld toont de gekozen kwast. Selecteer de grootte en klik op de kaart.",
          "Gebruik het watergereedschap voor rivieren, eilanden en meren. Laat water en land goed aansluiten. Bouw een brug waar een spoorweg het water oversteekt.",
          "Met het tegelpalet kun je losse terrein- en objecttegels aanpassen. Controleer de kaart op verschillende zoomstanden en vanuit andere richtingen."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Steden en industrie bouwen",
        "paragraphs": [
          "Plaats gebouwen en fabrieken via de juiste categorieën. Reserveer ruimte voor opslagplaatsen, toegankelijke stations en toekomstige sporen. Bekijk de oriëntaties in de moderne voorbeelden.",
          "Vorm het platteland met akkers en weilanden. De moderne weergave verbindt aangrenzende velden en toont dier- en wateranimaties. Luchthavens en havens voegen grote vervoerslocaties toe.",
          "Controleer het landschap vanuit verschillende richtingen en zoomstanden."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Sporen, stations en treinen",
        "paragraphs": [
          "Bouw doorlopende sporen met rechte stukken en bochten. Kies stations met het perron naast het bedoelde spoor. Laat voldoende aansluitruimte aan beide uiteinden.",
          "Plaats treinen op geschikt spoor en wijs hun richting toe voor het beginscenario. Controleer kruisingen, toegang tot stations en spooreinden.",
          "De editor maakt de beginvoorwaarden. Open het scenario in het spel om verkeer, haltes, reizigers en leveringen te testen."
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "Startkapitaal en wissen",
        "paragraphs": [
          "Stel het startkapitaal en de kenmerken van het scenario in met het geldgereedschap. Bepaal een budget dat bij het geplande netwerk past.",
          "Het wispalet laat categorieën als treinen, sporen, bergen of kaartinhoud verwijderen. Controleer de keuze en bevestig alleen als je die objecten wilt verwijderen.",
          "Bewaar vóór uitgebreide wisacties een eerdere versie van de kaart. Zo kun je met die versie verder werken."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Weergave, opslaan en testen",
        "paragraphs": [
          "Gebruik dezelfde pijltoetsen, rechtermuisknop, scrollzoom en rotatie als in het moderne spel. Resolutie, schermvullende modus, weergave en taal staan onder Voorkeuren.",
          "Kies in Voorkeuren ‘Werkbalk onderaan’ om de werkbalk over de volle breedte onderaan vast te zetten. Schakel dit uit om de verplaatsbare verticale werkbalk terug te krijgen.",
          "Schakel ‘Spoorwegcursor’ uit in de voorkeuren voor de macOS-aanwijzer.",
          "Schakel ‘Scrollen aan de rand’ in en houd de aanwijzer bij de rand van de zichtbare kaart om deze te verplaatsen. Op Retina-schermen schalen beide aanwijzers mee met de informatievensters.",
          "Sla je scenario via Bestand in een persoonlijke map buiten de gegenereerde GameData-map op. Geef ieder ontwerp een eigen bestandsnaam.",
          "Open de kaart in A-Train III en controleer de eerste treinritten en beginsituatie van de financiën. Keer naar Construction Set terug om de kaart te verbeteren. In Help kun je zoeken, van taal wisselen en tekst vergroten."
        ],
        "image": "construction-set.jpg"
      }
    ]
  },
  "EL": {
    "name": "Ελληνικά",
    "ui": [
      "Οδηγός A-Train III",
      "Οδηγός Construction Set",
      "Αναζήτηση στον οδηγό",
      "Αρχική",
      "Πίσω",
      "Μπροστά",
      "Περιεχόμενα",
      "Σχεδίασε το σιδηροδρομικό σου δίκτυο",
      "Δημιούργησε τον δικό σου κόσμο",
      "Αποτελέσματα αναζήτησης",
      "Δεν βρέθηκαν σχετικά θέματα"
    ],
    "game": [
      {
        "title": "Ξεκινώντας",
        "paragraphs": [
          "Άνοιξε το A-Train III και εισήγαγε το δικό σου a-train.zip από τον εκκινητή. Οι τρεις απαραίτητες δισκέτες Macintosh ελέγχονται και τα δεδομένα δημιουργούνται στο Application Support. Επίλεξε παιχνίδι και κατάλληλο σενάριο.",
          "Εξέτασε το τοπίο και το διαθέσιμο κεφάλαιο. Βρες δύο πόλεις με χώρο για σταθμούς και μια συνεχή σιδηροδρομική γραμμή. Διατήρησε μετρητά για τρένα, σταθμούς και λειτουργικά έξοδα.",
          "Το παιχνίδι και το Construction Set χρησιμοποιούν τα ίδια εισαγόμενα δεδομένα, αλλά αποθηκεύουν χωριστές ρυθμίσεις προβολής."
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "Πλοήγηση στον χάρτη",
        "paragraphs": [
          "Μετακίνησε τον χάρτη με τα βέλη του πληκτρολογίου ή σύρε το τοπίο κρατώντας πατημένο το δεξί κουμπί του ποντικιού. Ένα δεξί κλικ χωρίς σύρσιμο κλείνει το ενεργό εργαλείο. Μπορείς επίσης να χρησιμοποιήσεις τον δορυφορικό χάρτη.",
          "Κύλησε τη ροδέλα πάνω από τον χάρτη για μεγέθυνση ή σμίκρυνση γύρω από τον δείκτη ή χρησιμοποίησε τις πέντε βαθμίδες της εργαλειοθήκης. Στα σύγχρονα γραφικά η περιστροφή αλλάζει την όψη κατά 90 μοίρες.",
          "Ρύθμισε την ταχύτητα της προσομοίωσης με τα κουμπιά μείον και συν. Πάτησε P για παύση στη σύγχρονη προβολή. P ή Esc συνεχίζει τη λειτουργία. Τα τρένα, η μουσική και οι κινήσεις του τοπίου σταματούν στην παύση."
        ],
        "image": "satellite.jpg"
      },
      {
        "title": "Κατασκευή σιδηροδρομικής γραμμής",
        "paragraphs": [
          "Άνοιξε το εργαλείο γραμμών, επίλεξε κατασκευή και σύνδεσε τους σχεδιασμένους σταθμούς με συνεχόμενα τμήματα. Οι ευθείες και οι καμπύλες πρέπει να ενώνονται σωστά. Άφησε χώρο κοντά σε κτίρια, ακτές και εμπόδια.",
          "Επίλεξε τύπο και προσανατολισμό σταθμού που ταιριάζουν στην παρακείμενη γραμμή. Η προεπισκόπηση δείχνει την πλευρά της αποβάθρας. Άφησε χώρο για την άφιξη και αναχώρηση των τρένων.",
          "Έλεγξε ολόκληρη τη γραμμή πριν αγοράσεις τρένο. Τα άκρα της πρέπει να επιτρέπουν την επιθυμητή διαδρομή και οι σταθμοί να βρίσκονται δίπλα στη γραμμή."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Αγορά και τοποθέτηση τρένων",
        "paragraphs": [
          "Εξέτασε τους τύπους και τις συνθέσεις των τρένων στην αγορά οχημάτων. Τα επιβατικά τρένα εξυπηρετούν κατοικημένες περιοχές και τα εμπορευματικά μεταφέρουν υλικά. Σύγκρινε το κόστος με τα διαθέσιμα μετρητά.",
          "Άνοιξε την τοποθέτηση τρένων και επίλεξε ένα διαθέσιμο τρένο από τον αριθμημένο κατάλογο. Κάνε κλικ σε κατάλληλη γραμμή και επίλεξε την κατεύθυνση με τα βέλη. Άφησε ελεύθερο χώρο για ολόκληρη τη σύνθεση.",
          "Στα σύγχρονα γραφικά κάνε κλικ σε κινούμενο τρένο και επίλεξε ακολούθηση, ή διάλεξε τον αριθμό του στη δορυφορική προβολή. Η κάμερα ακολουθεί το τρένο μέχρι να σταματήσεις την παρακολούθηση."
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "Δρομολόγια και εμπορεύματα",
        "paragraphs": [
          "Χρησιμοποίησε τα δρομολόγια για να ορίσεις στάσεις και διαδρομές. Η κατεύθυνση, οι προγραμματισμένες στάσεις και η αναχώρηση καθορίζουν την πορεία. Βεβαιώσου ότι τα τρένα σταματούν στις επιθυμητές αποβάθρες.",
          "Οι επιβατικές υπηρεσίες συνδέουν κατοικημένες συνοικίες. Τα εμπορευματικά τρένα μεταφέρουν υλικά από εργοστάσια προς περιοχές κατασκευών. Έλεγξε το φορτίο του τρένου και τα ορατά αποθέματα του εργοστασίου.",
          "Δημιούργησε κατάλληλες γραμμές και σταθμούς κοντά στους παραγωγούς και τους αποδέκτες. Παρατήρησε μια πλήρη στάση, φόρτωση και αναχώρηση πριν επεκτείνεις τη διαδρομή."
        ],
        "image": "freight.jpg"
      },
      {
        "title": "Ανάπτυξη πόλεων",
        "paragraphs": [
          "Παρατήρησε την περιοχή γύρω από επιτυχημένους σταθμούς. Η πρόσβαση επιβατών, τα οικοδομικά υλικά και η διαθέσιμη γη συμβάλλουν στην ανάπτυξη. Επέκτεινε σταδιακά το δίκτυο για να εξυπηρετεί νέες συνοικίες.",
          "Χρησιμοποίησε τις κατηγορίες κατασκευών για εργοστάσια, κατοικίες, καταστήματα, ξενοδοχεία και εγκαταστάσεις αναψυχής. Έλεγξε το κόστος και κράτησε χώρο για μελλοντικές γραμμές και αποβάθρες.",
          "Οι αναφορές ανάπτυξης και θυγατρικών παρουσιάζουν τις αλλαγές στην πόλη και τη βιομηχανία. Συνυπολόγισε τη ζήτηση και τα έσοδα πριν σχεδιάσεις νέα διακλάδωση."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Οικονομικά και μετοχές",
        "paragraphs": [
          "Με σύγχρονα γραφικά και κατακόρυφη γραμμή εργαλείων, η μαύρη λωρίδα κάτω αριστερά δείχνει ημερομηνία, ώρα, περιουσία και μετρητά. Τα μετρητά χρηματοδοτούν νέες γραμμές, τρένα και κατασκευές. Ο ισολογισμός και οι αναφορές δείχνουν έσοδα, έξοδα και φόρους.",
          "Έλεγξε τα οικονομικά του σιδηροδρόμου πριν από δαπανηρά έργα. Χρησιμοποίησε τραπεζικά δάνεια μόνο όταν τα αναμενόμενα έσοδα μπορούν να καλύψουν το κόστος. Διατήρησε διαθέσιμα μετρητά.",
          "Το χρηματιστήριο λειτουργεί τις αναγραφόμενες ώρες. Επίλεξε εταιρεία, εξέτασε το διάγραμμα και την προμήθεια, πληκτρολόγησε ποσότητα και επιβεβαίωσε αν επαρκούν τα χρήματα. Και οι 24 εταιρείες έχουν πραγματικά ονόματα, όπως IBM και Toyota. Οι τιμές προσομοιώνονται."
        ],
        "image": "stocks.jpg"
      },
      {
        "title": "Ιδιοκτησία και κατεδάφιση",
        "paragraphs": [
          "Στη σύγχρονη προβολή χρησιμοποίησε το κουμπί ιδιοκτησίας δίπλα στην μπουλντόζα. Τα οικόπεδα και οι εγκαταστάσεις σου επισημαίνονται με ημιδιαφανές πράσινο. Μπορείς να εναλλάσσεις την προβολή ορίων των οικοπέδων.",
          "Η μπουλντόζα αφαιρεί επιλέξιμες δικές σου γραμμές, σταθμούς, κτίρια ή οικόπεδα χωρίς να χρειάζεται να ανοίξεις κάθε κατηγορία κατασκευών. Μπορεί επίσης να επιστρέψει ένα ενεργό τρένο στο αμαξοστάσιο.",
          "Έλεγξε το επισημασμένο αντικείμενο πριν το κατεδαφίσεις. Η αφαίρεση έχει οικονομικές συνέπειες και ενδέχεται να διακόψει λειτουργούσες γραμμές."
        ],
        "image": "property.jpg"
      },
      {
        "title": "Σύγχρονο τοπίο και μουσική",
        "paragraphs": [
          "Άλλαξε ανεξάρτητα γραφικά και μουσική στις προτιμήσεις. Το νέο τοπίο περιλαμβάνει λεπτομερείς εγκαταστάσεις, συνεχόμενα χωράφια, σημειωμένους χώρους αποθήκευσης και νέα παράθυρα. Στην αρχική εμφάνιση τα νέα κουμπιά ζουμ και ταχύτητας ταιριάζουν με το κλασικό ύφος.",
          "Τη νύχτα τα φωτισμένα παράθυρα φωτίζουν το έδαφος. Οι προβολείς ακολουθούν την κατεύθυνση του τρένου, μαζί με τα κόκκινα πίσω φώτα και τον φωτισμό αποβάθρας. Πάπιες, αγελάδες, πουλιά, αεροπλάνα, ελικόπτερα, κυματισμοί και σιντριβάνια ζωντανεύουν το τοπίο.",
          "Επίλεξε τη νέα μουσική που δημιουργήθηκε με AI, με εποχικά θέματα, σύντομα μουσικά σήματα και γιορτινές συνθέσεις, ή την αρχική μουσική. Η μουσική συνδυάζεται ανεξάρτητα με τα γραφικά."
        ],
        "image": "night.jpg"
      },
      {
        "title": "Προβολή, γλώσσα και βοήθεια",
        "paragraphs": [
          "Στη σύγχρονη προβολή άνοιξε τις προτιμήσεις με το γρανάζι δίπλα στο + της ταχύτητας. Στην κλασική προβολή χρησιμοποίησε το μενού επιλογών.",
          "Στις προτιμήσεις ρύθμισε την ανάλυση παραθύρου, την πλήρη οθόνη, την ομαλή μεγέθυνση, την κίνηση τρένων και το μέγεθος των πάνελ. Τα εγγενή μενού macOS ακολουθούν τη γλώσσα του συστήματος· η γλώσσα του παιχνιδιού επιλέγεται χωριστά.",
          "Επίλεξε «Γραμμή εργαλείων κάτω» στις προτιμήσεις για να στερεώσεις τη γραμμή σε όλο το πλάτος της κάτω πλευράς του παραθύρου. Απενεργοποίησε την επιλογή για να επαναφέρεις την κινητή κατακόρυφη γραμμή. Η ημερομηνία, η ώρα και τα μετρητά εμφανίζονται δεξιά στην κάτω γραμμή. Τα ποσά στη γραμμή μενού κρύβονται.",
          "Μετακινήστε τον δείκτη στο πάνω άκρο του παραθύρου του παιχνιδιού ή πατήστε Tab για να εμφανιστεί το μενού. Απενεργοποιήστε την «Αυτόματη απόκρυψη μενού» στις προτιμήσεις για να παραμείνει ορατό.",
          "Απενεργοποιήστε την επιλογή «Δείκτης με ράγες» στις προτιμήσεις για να χρησιμοποιήσετε τον δείκτη του macOS.",
          "Ενεργοποίησε την «Κύλιση στα άκρα» και κράτησε τον δείκτη κοντά στην άκρη του χάρτη για να τον μετακινήσεις. Στις οθόνες Retina και οι δύο δείκτες μεγεθύνονται μαζί με τα παράθυρα πληροφοριών.",
          "Άνοιξε τη Βοήθεια για να διαβάσεις τον εικονογραφημένο οδηγό, να αναζητήσεις θέματα και να αλλάξεις γλώσσα. Ρύθμισε το ζουμ με μείον και συν ή Command-μείον/Command-ίσον. Command-0 επαναφέρει το μέγεθος.",
          "Αν υπάρχουν τοπικά επεξεργασμένα εγχειρίδια OCR, άνοιξέ τα από τη Βοήθεια. Τα αρχικά PDF και συμπληρώματα μπορούν να εισαχθούν από το δικό σου Macintosh ZIP και παραμένουν στο προσωπικό Application Support."
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "Αποθήκευση και επεξεργασία σεναρίων",
        "paragraphs": [
          "Αποθήκευε τακτικά την πρόοδο από το μενού Αρχείο, κατά προτίμηση σε προσωπικό φάκελο έξω από το δημιουργημένο GameData. Χρησιμοποίησε διακριτά ονόματα για κάθε σενάριο και αντίγραφα ασφαλείας.",
          "Άνοιξε το Construction Set από το μενού Αρχείο ή τον εκκινητή. Όταν ανοίξει ο επεξεργαστής, το παιχνίδι που εκτελείται τίθεται αυτόματα σε παύση. Συνέχισε όταν είσαι έτοιμος.",
          "Η εφαρμογή ενημερώνεται ανεξάρτητα από τις εισαγόμενες δισκέτες και τις αποθηκεύσεις. Σε άλλον Mac εισήγαγε το δικό σου αρχείο Macintosh και αντέγραψε τις προσωπικές αποθηκεύσεις."
        ],
        "image": "construction-set.jpg"
      }
    ],
    "editor": [
      {
        "title": "Νέος χάρτης",
        "paragraphs": [
          "Άνοιξε το Construction Set από τον εκκινητή ή το παιχνίδι. Το παιχνίδι τίθεται αυτόματα σε παύση. Ο επεξεργαστής έχει δικό του παράθυρο και χωριστές ρυθμίσεις προβολής και γλώσσας.",
          "Στη σύγχρονη προβολή διάλεξε το κενό χορτολιβαδικό τοπίο για νέο σενάριο ή έναν από τους έξι χάρτες παραδειγμάτων για επεξεργασία.",
          "Κράτησε αντίγραφο πριν αλλάξεις έναν υπάρχοντα χάρτη. Σχεδίασε χώρο για πόλεις, εργοστάσια, σταθμούς και συνδέσεις."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Έδαφος και νερά",
        "paragraphs": [
          "Διαμόρφωσε το έδαφος με τα εργαλεία βουνών και εδάφους. Η σύγχρονη προεπισκόπηση δείχνει το επιλεγμένο πινέλο. Επίλεξε μέγεθος και κάνε κλικ στον χάρτη.",
          "Χρησιμοποίησε το εργαλείο νερού για ποτάμια, νησιά και λίμνες. Διατήρησε τη συνέχεια του εδάφους και των ακτών. Χρησιμοποίησε γέφυρα όπου η γραμμή περνά από νερό.",
          "Με την παλέτα πλακιδίων επεξεργάζεσαι μεμονωμένα τμήματα εδάφους. Έλεγξε τον χάρτη με διαφορετικές βαθμίδες ζουμ και προσανατολισμούς."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Πόλεις και βιομηχανίες",
        "paragraphs": [
          "Τοποθέτησε κτίρια και εργοστάσια με τις αντίστοιχες κατηγορίες. Πρόβλεψε χώρους αποθήκευσης, προσβάσιμους σταθμούς και μελλοντικές γραμμές. Η προεπισκόπηση δείχνει τις διαθέσιμες κατευθύνσεις.",
          "Χρησιμοποίησε καλλιέργειες και βοσκοτόπια στις αγροτικές περιοχές. Η σύγχρονη προβολή ενώνει γειτονικά χωράφια και κινεί τα ζώα και το νερό. Τα εργαλεία αεροδρομίων και λιμανιών προσθέτουν μεγάλες εγκαταστάσεις.",
          "Εξέτασε το ολοκληρωμένο τοπίο από άλλες κατευθύνσεις και επίπεδα ζουμ."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Γραμμές, σταθμοί και τρένα",
        "paragraphs": [
          "Σύνδεσε ευθείες και καμπύλες γραμμές. Επίλεξε προσανατολισμό σταθμού που βάζει την αποβάθρα δίπλα στην προβλεπόμενη γραμμή. Άφησε χώρο πρόσβασης στα άκρα.",
          "Για την αρχική κατάσταση του σεναρίου τοποθέτησε τρένα σε κατάλληλες γραμμές και διάλεξε κατεύθυνση. Έλεγξε διασταυρώσεις, πρόσβαση σε σταθμούς και τερματισμούς.",
          "Ο επεξεργαστής καθορίζει τις αρχικές συνθήκες. Άνοιξε το σενάριο στο παιχνίδι για να δοκιμάσεις την κυκλοφορία, τις στάσεις, τους επιβάτες και τις μεταφορές υλικών."
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "Αρχικό κεφάλαιο και διαγραφή",
        "paragraphs": [
          "Ρύθμισε το αρχικό κεφάλαιο και τα χαρακτηριστικά του σεναρίου με το εργαλείο χρημάτων. Διάλεξε προϋπολογισμό κατάλληλο για το σχεδιασμένο δίκτυο.",
          "Η παλέτα διαγραφής αφαιρεί κατηγορίες όπως τρένα, γραμμές, βουνά ή περιεχόμενα του χάρτη. Διάβασε την επιλογή και επιβεβαίωσε μόνο αν θέλεις να τα διαγράψεις.",
          "Φύλαξε μια προηγούμενη έκδοση πριν από μεγάλες διαγραφές. Μπορείς να τη χρησιμοποιήσεις ξανά για νέο σχεδιασμό."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Προβολή, αποθήκευση και δοκιμή",
        "paragraphs": [
          "Χρησιμοποίησε τα βέλη, το σύρσιμο με το δεξί κουμπί, τη ροδέλα και την περιστροφή όπως στο σύγχρονο παιχνίδι. Ανάλυση, πλήρης οθόνη, γραφικά και γλώσσα ρυθμίζονται από τις προτιμήσεις.",
          "Επίλεξε «Γραμμή εργαλείων κάτω» στις προτιμήσεις για να στερεώσεις τη γραμμή σε όλο το πλάτος της κάτω πλευράς του παραθύρου. Απενεργοποίησε την επιλογή για να επαναφέρεις την κινητή κατακόρυφη γραμμή.",
          "Απενεργοποιήστε την επιλογή «Δείκτης με ράγες» στις προτιμήσεις για να χρησιμοποιήσετε τον δείκτη του macOS.",
          "Ενεργοποίησε την «Κύλιση στα άκρα» και κράτησε τον δείκτη κοντά στην άκρη του χάρτη για να τον μετακινήσεις. Στις οθόνες Retina και οι δύο δείκτες μεγεθύνονται μαζί με τα παράθυρα πληροφοριών.",
          "Αποθήκευσε το σενάριο από το Αρχείο σε προσωπικό φάκελο έξω από το δημιουργημένο GameData. Χρησιμοποίησε χωριστά ονόματα για κάθε σχέδιο.",
          "Άνοιξε τον αποθηκευμένο χάρτη στο A-Train III και έλεγξε τις πρώτες διαδρομές και τα αρχικά οικονομικά. Επίστρεψε στον επεξεργαστή για βελτιώσεις. Στη Βοήθεια μπορείς να αναζητήσεις θέματα, να αλλάξεις γλώσσα και να μεγεθύνεις το κείμενο."
        ],
        "image": "construction-set.jpg"
      }
    ]
  },
  "IT": {
    "name": "Italiano",
    "ui": [
      "Guida A-Train III",
      "Guida Construction Set",
      "Cerca nella guida",
      "Home",
      "Indietro",
      "Avanti",
      "Indice",
      "Progetta la tua ferrovia",
      "Crea il tuo mondo",
      "Risultati di ricerca",
      "Nessun argomento corrispondente"
    ],
    "game": [
      {
        "title": "Per iniziare",
        "paragraphs": [
          "Apri A-Train III e importa il tuo a-train.zip nel launcher. I tre dischi Macintosh necessari vengono verificati e le risorse del gioco sono preparate in Application Support. Scegli Gioca e uno scenario adatto alla tua esperienza.",
          "Esamina il paesaggio e il capitale disponibile. Individua due centri con spazio sufficiente per stazioni e una ferrovia continua. Conserva liquidità per acquistare treni, costruire stazioni e pagare i costi operativi.",
          "Il gioco e Construction Set condividono i dati importati e salvano separatamente le impostazioni dello schermo."
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "Spostarsi sulla mappa",
        "paragraphs": [
          "Usa i tasti freccia oppure trascina il paesaggio tenendo premuto il tasto destro del mouse. Un clic destro senza trascinare chiude il pannello o lo strumento attivo. Puoi navigare anche dalla vista Satellitare.",
          "Scorri la rotella del mouse sopra la mappa per lo zoom attorno al puntatore o usa i cinque livelli della barra degli strumenti. Con la grafica moderna il pulsante di rotazione permette quattro viste ruotate di 90 gradi.",
          "Regola la velocità con i pulsanti meno e più. Premi P per mettere in pausa la modalità moderna e P o Esc per riprendere. Durante la pausa si fermano i treni, la musica e le animazioni del paesaggio."
        ],
        "image": "satellite.jpg"
      },
      {
        "title": "Costruire una ferrovia",
        "paragraphs": [
          "Apri lo strumento binari, scegli Costruisci e collega le stazioni previste con segmenti continui. Rettilinei e curve devono raccordarsi nella direzione corretta. Lascia spazio vicino agli edifici, alle rive e agli ostacoli.",
          "Scegli un tipo e un orientamento della stazione compatibili con il binario adiacente. L'anteprima mostra il lato della piattaforma. Lascia spazio per la stazione e per l'arrivo e la partenza dei treni.",
          "Verifica tutta la linea prima di acquistare un treno. Le estremità devono consentire il percorso previsto e le stazioni devono servire effettivamente i binari."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Acquistare e collocare i treni",
        "paragraphs": [
          "Nel mercato dei veicoli consulta i tipi di treno e le composizioni. I treni passeggeri servono i quartieri residenziali, mentre quelli merci trasportano i materiali da costruzione. Confronta i costi e il denaro disponibile.",
          "Apri Colloca treni, scegli un treno disponibile dal registro numerato e fai clic su un binario compatibile. Usa le due frecce per impostare la direzione e assicurati che tutta la composizione abbia spazio.",
          "Con la grafica moderna, fai clic su un treno in movimento e scegli di seguirlo, oppure selezionalo nel registro Satellitare. La telecamera segue il treno attraverso la mappa finché non interrompi il tracciamento."
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "Orari e trasporto merci",
        "paragraphs": [
          "Usa gli orari per assegnare fermate e percorsi. Direzione, fermate programmate e comportamento alla partenza determinano il servizio. Controlla che il treno si fermi presso le piattaforme previste.",
          "I treni passeggeri collegano i quartieri popolati. Il trasporto merci porta materiali dalle fabbriche alle zone che ne hanno bisogno per costruire. Controlla il carico a bordo e le scorte visibili nel deposito della fabbrica.",
          "Predisponi binari e stazioni adatti presso le aree di produzione e ricezione. Osserva un ciclo completo di fermata, carico e partenza prima di estendere il tragitto."
        ],
        "image": "freight.jpg"
      },
      {
        "title": "Sviluppare le città",
        "paragraphs": [
          "Osserva le zone attorno alle stazioni utilizzate. L'accesso dei passeggeri, i materiali e il terreno disponibile sostengono lo sviluppo urbano. Espandi gradualmente la rete così da servire i nuovi quartieri.",
          "Usa le categorie di costruzione per fabbriche, abitazioni, negozi, alberghi e strutture ricreative. Controlla i costi e riserva spazio per binari e piattaforme futuri.",
          "I rapporti sulla crescita e sulle partecipazioni mostrano l'evoluzione di città e industrie. Valuta domanda e ricavi prima di progettare una nuova diramazione."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Finanze e azioni",
        "paragraphs": [
          "Con la grafica moderna e la barra verticale, la fascia nera in basso a sinistra mostra data, ora, patrimonio e contanti. Il contante paga binari, treni e costruzioni. Il patrimonio comprende i tuoi beni. Il bilancio e gli altri rapporti indicano entrate, uscite e imposte.",
          "Esamina i risultati della ferrovia prima di impegnarti in progetti costosi. Usa i prestiti bancari solo se i ricavi previsti possono sostenerne il costo. Conserva liquidità per gli acquisti.",
          "La borsa è aperta negli orari indicati. Scegli un'azienda, esamina il grafico e la commissione, inserisci la quantità e conferma se disponi di fondi sufficienti. Tutte le 24 società portano nomi reali, ad esempio IBM e Toyota. I prezzi sono simulati."
        ],
        "image": "stocks.jpg"
      },
      {
        "title": "Proprietà e demolizione",
        "paragraphs": [
          "Con la grafica moderna, fai clic sul pulsante delle proprietà accanto al bulldozer. Terreni e impianti della tua azienda vengono evidenziati in verde traslucido. Nelle preferenze puoi attivare i confini dei lotti.",
          "Il bulldozer rimuove binari, stazioni, edifici o terreni di tua proprietà senza aprire ogni singola categoria. Può anche togliere un treno attivo dai binari e riportarlo al deposito.",
          "Controlla l'oggetto evidenziato prima di demolire. La rimozione ha conseguenze economiche e può interrompere le linee in funzione."
        ],
        "image": "property.jpg"
      },
      {
        "title": "Paesaggio e musica moderni",
        "paragraphs": [
          "Nelle preferenze cambia grafica e musica indipendentemente. Il nuovo scenario include infrastrutture dettagliate, campi continui, aree di stoccaggio segnalate e nuove finestre. Con la grafica originale, i controlli di zoom e velocità adottano lo stile classico.",
          "Di notte le finestre illuminate proiettano luce sul terreno. I fari seguono il movimento del treno, mentre le luci posteriori rosse e l'illuminazione dei binari e delle piattaforme arricchiscono la scena. Anatre, mucche, uccelli, aerei, elicotteri, onde e fontane animano il paesaggio.",
          "Seleziona i nuovi brani generati con AI, tra cui temi stagionali, brevi segnali musicali e brani natalizi, oppure la musica originale. Le due scelte di grafica e musica sono indipendenti."
        ],
        "image": "night.jpg"
      },
      {
        "title": "Schermo, lingua e aiuto",
        "paragraphs": [
          "Con la grafica moderna, apri le preferenze con l’ingranaggio accanto al pulsante + della velocità. Con la grafica classica, usa il menu Opzioni.",
          "Nelle preferenze imposta la risoluzione, schermo intero, zoom fluido, movimento dei treni e dimensioni dei pannelli o della barra. I menu macOS seguono la lingua del sistema e quella del gioco è selezionabile separatamente.",
          "Attiva «Barra in basso» nelle preferenze per fissare la barra degli strumenti lungo tutto il bordo inferiore. Disattiva l’opzione per ripristinare la barra verticale mobile. La data, l’ora e i contanti compaiono a destra nella barra inferiore. Gli importi nella barra dei menu vengono nascosti.",
          "Sposta il puntatore sul bordo superiore della finestra di gioco o premi Tab per mostrare il menu. Disattiva «Nascondi menu autom.» nelle preferenze per tenerlo visibile.",
          "Disattiva «Cursore ferroviario» nelle preferenze per usare il puntatore di macOS.",
          "Attiva «Scorri ai bordi» e lascia il puntatore sul bordo visibile della mappa per spostarla. Sui display Retina entrambi i puntatori seguono le dimensioni delle finestre informative.",
          "Apri Aiuto per leggere questa guida illustrata, cercare argomenti e cambiare lingua. Usa meno e più o Comando-meno/Comando-uguale per ingrandire o ridurre. Comando-0 ripristina le dimensioni originali.",
          "Se disponi dei manuali OCR preparati localmente, puoi aprirli da Aiuto. I PDF originali e i supplementi si importano dal tuo ZIP Macintosh e restano nella tua cartella Application Support."
        ],
        "image": "launcher.jpg"
      },
      {
        "title": "Salvare e modificare scenari",
        "paragraphs": [
          "Salva regolarmente da File, preferibilmente in una cartella personale fuori dalla cache GameData. Dai nomi diversi agli scenari e conserva copie di sicurezza dei salvataggi importanti.",
          "Apri Construction Set dal menu File del gioco o dal launcher. L'editor mette automaticamente in pausa il gioco già in corso. Riprendilo quando sei pronto.",
          "Puoi aggiornare l'app indipendentemente dai dischi importati e dai salvataggi. Su un altro Mac importa il tuo archivio Macintosh e copia i tuoi salvataggi personali."
        ],
        "image": "construction-set.jpg"
      }
    ],
    "editor": [
      {
        "title": "Iniziare una nuova mappa",
        "paragraphs": [
          "Apri Construction Set dal launcher o dal gioco. La partita in corso viene messa automaticamente in pausa. L'editor ha una propria finestra e impostazioni indipendenti di schermo e lingua.",
          "Nella grafica moderna scegli il paesaggio vuoto per creare uno scenario oppure una delle sei mappe di esempio da modificare.",
          "Salva una copia prima di cambiare uno scenario esistente. Prevedi spazio per città, fabbriche, stazioni e collegamenti."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Terreno e acqua",
        "paragraphs": [
          "Modella il paesaggio con gli strumenti montagna e terreno. L'anteprima moderna mostra il pennello selezionato. Scegli la dimensione adatta e fai clic sulla mappa.",
          "Usa lo strumento acqua per creare fiumi, isole e laghi. Terreno e acqua devono collegarsi in modo coerente. Usa un ponte quando una ferrovia attraversa un corso d'acqua.",
          "La tavolozza delle tessere permette di modificare singoli elementi del terreno e strutture. Controlla la mappa con diversi livelli di zoom e orientamenti."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Costruire città e industrie",
        "paragraphs": [
          "Colloca gli edifici e le fabbriche mediante le categorie appropriate. Prevedi spazio per depositi, stazioni accessibili e binari futuri. Le anteprime moderne mostrano le orientazioni disponibili.",
          "Colture e pascoli caratterizzano le aree rurali. La grafica moderna unisce campi vicini e anima animali e acqua. Gli strumenti aeroporti e porti aggiungono grandi infrastrutture di trasporto.",
          "Esamina la regione completata da diverse direzioni e livelli di zoom."
        ],
        "image": "day.jpg"
      },
      {
        "title": "Binari, stazioni e treni",
        "paragraphs": [
          "Collega segmenti rettilinei e curvi. Scegli l'orientamento della stazione con il marciapiede accanto al binario previsto. Lascia spazio utile a entrambe le estremità.",
          "Per lo scenario di partenza, colloca i treni su binari compatibili e scegli la direzione. Verifica gli incroci, gli accessi alle stazioni e le estremità della linea.",
          "L'editor definisce le condizioni iniziali. Apri lo scenario nel gioco per provare il traffico, le fermate, i passeggeri e le consegne di materiali."
        ],
        "image": "ride-along.jpg"
      },
      {
        "title": "Capitale iniziale e cancellazione",
        "paragraphs": [
          "Imposta il capitale iniziale e le caratteristiche dello scenario con lo strumento denaro. Scegli un budget adatto alla rete che sarà costruita.",
          "La tavolozza Cancella permette di rimuovere categorie, tra cui treni, binari, montagne o il contenuto della mappa. Leggi la scelta e conferma solo se intendi eliminare quei contenuti.",
          "Conserva una versione precedente prima di eseguire cancellazioni estese. Potrai usarla come punto di partenza per rivedere il progetto."
        ],
        "image": "construction-set.jpg"
      },
      {
        "title": "Vista, salvataggio e prova",
        "paragraphs": [
          "Usa tasti freccia, trascinamento destro, zoom con la rotella e rotazione come nel gioco moderno. La risoluzione, schermo intero, grafica e lingua si trovano nelle preferenze.",
          "Attiva «Barra in basso» nelle preferenze per fissare la barra degli strumenti lungo tutto il bordo inferiore. Disattiva l’opzione per ripristinare la barra verticale mobile.",
          "Disattiva «Cursore ferroviario» nelle preferenze per usare il puntatore di macOS.",
          "Attiva «Scorri ai bordi» e lascia il puntatore sul bordo visibile della mappa per spostarla. Sui display Retina entrambi i puntatori seguono le dimensioni delle finestre informative.",
          "Salva lo scenario da File in una cartella personale fuori dalla cache GameData generata. Usa un nome diverso per ogni progetto.",
          "Apri la mappa salvata in A-Train III e controlla i primi servizi e le finanze iniziali. Torna a Construction Set per perfezionare il disegno. In Aiuto puoi cercare, cambiare lingua e ingrandire il testo."
        ],
        "image": "construction-set.jpg"
      }
    ]
  }
};
