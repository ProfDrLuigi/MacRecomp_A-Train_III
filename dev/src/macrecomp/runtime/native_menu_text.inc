/* Native AppKit menu titles follow the host's preferred language.
 * The game's internal language and Macintosh text encoding are independent.
 * Columns: German, French, Spanish, Japanese, Simplified Chinese, Dutch,
 * Greek and Italian. English keys also serve as the English fallback. */
static NSInteger host_menu_language(void) {
    NSArray *codes=@[@"en",@"de",@"fr",@"es",@"ja",@"zh",@"nl",@"el",@"it"];
    NSArray *preferred=[NSUserDefaults.standardUserDefaults arrayForKey:@"AppleLanguages"];
    if(!preferred.count)preferred=NSLocale.preferredLanguages;
    NSCharacterSet *separators=[NSCharacterSet characterSetWithCharactersInString:@"-_"];
    for(NSString *locale in preferred){
        NSString *code=[locale componentsSeparatedByCharactersInSet:separators].firstObject.lowercaseString;
        NSUInteger index=[codes indexOfObject:code];
        if(index!=NSNotFound)return (NSInteger)index;
    }
    return 0;
}
NSString *mr_host_menu_title(NSString *key) {
    static NSDictionary *translations;
    if(!translations)translations=[@{
        @"About %@": @[@"Über %@", @"À propos de %@", @"Acerca de %@", @"%@について", @"关于%@", @"Over %@", @"Σχετικά με το %@", @"Informazioni su %@"],
        @"Settings…": @[@"Einstellungen…", @"Réglages…", @"Ajustes…", @"設定…", @"设置…", @"Instellingen…", @"Ρυθμίσεις…", @"Impostazioni…"],
        @"Preferences…": @[@"Einstellungen…", @"Préférences…", @"Preferencias…", @"環境設定…", @"偏好设置…", @"Voorkeuren…", @"Προτιμήσεις…", @"Preferenze…"],
        @"Services": @[@"Dienste", @"Services", @"Servicios", @"サービス", @"服务", @"Voorzieningen", @"Υπηρεσίες", @"Servizi"],
        @"Hide %@": @[@"%@ ausblenden", @"Masquer %@", @"Ocultar %@", @"%@を非表示", @"隐藏%@", @"Verberg %@", @"Απόκρυψη %@", @"Nascondi %@"],
        @"Hide Others": @[@"Andere ausblenden", @"Masquer les autres", @"Ocultar otras apps", @"ほかを非表示", @"隐藏其他应用", @"Verberg andere", @"Απόκρυψη άλλων", @"Nascondi altre"],
        @"Show All": @[@"Alle einblenden", @"Tout afficher", @"Mostrar todo", @"すべてを表示", @"全部显示", @"Toon alles", @"Εμφάνιση όλων", @"Mostra tutte"],
        @"Quit %@": @[@"%@ beenden", @"Quitter %@", @"Salir de %@", @"%@を終了", @"退出%@", @"Stop %@", @"Τερματισμός %@", @"Esci da %@"],
        @"Window": @[@"Fenster", @"Fenêtre", @"Ventana", @"ウインドウ", @"窗口", @"Venster", @"Παράθυρο", @"Finestra"],
        @"Close": @[@"Schließen", @"Fermer", @"Cerrar", @"閉じる", @"关闭", @"Sluit", @"Κλείσιμο", @"Chiudi"],
        @"Minimize": @[@"Im Dock ablegen", @"Réduire", @"Minimizar", @"しまう", @"最小化", @"Minimaliseer", @"Ελαχιστοποίηση", @"Contrai"],
        @"Zoom": @[@"Zoomen", @"Agrandir", @"Zoom", @"拡大／縮小", @"缩放", @"Vergroot/verklein", @"Ζουμ", @"Zoom"],
        @"Enter Full Screen": @[@"Vollbildmodus starten", @"Activer le mode plein écran", @"Activar pantalla completa", @"フルスクリーンにする", @"进入全屏幕", @"Schakel schermvullend in", @"Είσοδος σε πλήρη οθόνη", @"Attiva modalità a tutto schermo"],
        @"Exit Full Screen": @[@"Vollbildmodus beenden", @"Quitter le mode plein écran", @"Salir de pantalla completa", @"フルスクリーンを解除", @"退出全屏幕", @"Schakel schermvullend uit", @"Έξοδος από πλήρη οθόνη", @"Disattiva modalità a tutto schermo"],
        @"Bring All to Front": @[@"Alle nach vorne bringen", @"Tout ramener au premier plan", @"Traer todo al frente", @"すべてを手前に移動", @"前置全部窗口", @"Breng alles naar voorgrond", @"Μεταφορά όλων στο προσκήνιο", @"Porta tutto in primo piano"],
        @"Move & Resize": @[@"Bewegen & Größe ändern", @"Déplacer et redimensionner", @"Mover y cambiar tamaño", @"移動とサイズ変更", @"移动与调整大小", @"Verplaats en wijzig grootte", @"Μετακίνηση και αλλαγή μεγέθους", @"Sposta e ridimensiona"],
        @"Center": @[@"Zentrieren", @"Centrer", @"Centrar", @"中央揃え", @"居中", @"Centreer", @"Κεντράρισμα", @"Centra"],
        @"Fill": @[@"Füllen", @"Remplir", @"Rellenar", @"拡大して埋める", @"填充", @"Vul", @"Γέμισμα", @"Riempi"],
        @"Language": @[@"Sprache", @"Langue", @"Idioma", @"言語", @"语言", @"Taal", @"Γλώσσα", @"Lingua"],
        @"Display": @[@"Darstellung", @"Affichage", @"Pantalla", @"表示", @"显示", @"Weergave", @"Προβολή", @"Vista"],
        @"Help": @[@"Hilfe", @"Aide", @"Ayuda", @"ヘルプ", @"帮助", @"Help", @"Βοήθεια", @"Aiuto"],
        @"Resolution": @[@"Auflösung", @"Résolution", @"Resolución", @"解像度", @"分辨率", @"Resolutie", @"Ανάλυση", @"Risoluzione"],
        @"Full screen": @[@"Vollbild", @"Plein écran", @"Pantalla completa", @"フルスクリーン", @"全屏幕", @"Schermvullend", @"Πλήρης οθόνη", @"Schermo intero"],
        @"Smooth zoom": @[@"Weiche Zoom-Skalierung", @"Lissage du zoom", @"Suavizar zoom", @"滑らかな拡大縮小", @"平滑缩放", @"Vloeiend zoomen", @"Ομαλό ζουμ", @"Zoom fluido"],
        @"Smooth train motion": @[@"Flüssige Zugbewegung", @"Animation fluide des trains", @"Movimiento fluido de trenes", @"滑らかな列車の動き", @"平滑列车运动", @"Vloeiende treinbeweging", @"Ομαλή κίνηση τρένων", @"Movimento fluido dei treni"],
        @"Original graphics": @[@"Grafik – Original", @"Graphismes d’origine", @"Gráficos originales", @"オリジナルグラフィック", @"原版画面", @"Originele beelden", @"Αρχικά γραφικά", @"Grafica originale"],
        @"Modern graphics": @[@"Grafik – Modern", @"Graphismes modernes", @"Gráficos modernos", @"モダングラフィック", @"现代画面", @"Moderne beelden", @"Σύγχρονα γραφικά", @"Grafica moderna"],
        @"Original music": @[@"Musik – Original", @"Musique d’origine", @"Música original", @"オリジナル音楽", @"原版音乐", @"Originele muziek", @"Αρχική μουσική", @"Musica originale"],
        @"Modern music": @[@"Musik – Modern", @"Musique moderne", @"Música moderna", @"モダン音楽", @"现代音乐", @"Moderne muziek", @"Σύγχρονη μουσική", @"Musica moderna"],
        @"Property lines": @[@"Grundstücksgrenzen", @"Limites des parcelles", @"Límites de parcelas", @"敷地境界", @"地块边界", @"Perceelgrenzen", @"Όρια οικοπέδων", @"Confini delle proprietà"],
        @"Windows and Toolbar …": @[@"Fenster und Werkzeugleiste …", @"Fenêtres et barre d’outils …", @"Ventanas y barra de herramientas …", @"ウインドウとツールバー…", @"窗口和工具栏…", @"Vensters en werkbalk…", @"Παράθυρα και εργαλειοθήκη…", @"Finestre e barra strumenti…"],
        @"A-Train Help…": @[@"A-Train-Hilfe…", @"Aide A-Train…", @"Ayuda de A-Train…", @"A-Trainヘルプ…", @"A-Train帮助…", @"A-Train-help…", @"Βοήθεια A-Train…", @"Aiuto A-Train…"],
        @"Construction Set Help…": @[@"Construction-Set-Hilfe…", @"Aide Construction Set…", @"Ayuda de Construction Set…", @"コンストラクションセットのヘルプ…", @"地图编辑器帮助…", @"Construction Set-help…", @"Βοήθεια Construction Set…", @"Aiuto Construction Set…"],
        @"Original manual (English) …": @[@"Originalhandbuch (Englisch) …", @"Manuel original (anglais) …", @"Manual original (inglés) …", @"原版マニュアル（英語）…", @"原版手册（英语）…", @"Oorspronkelijke handleiding (Engels)…", @"Αρχικό εγχειρίδιο (Αγγλικά)…", @"Manuale originale (inglese)…"],
        @"French manual …": @[@"Französisches Handbuch …", @"Manuel français …", @"Manual francés …", @"フランス語マニュアル…", @"法语手册…", @"Franse handleiding…", @"Γαλλικό εγχειρίδιο…", @"Manuale francese…"],
        @"Modern guide…": @[@"Modernes Handbuch…", @"Guide moderne…", @"Guía moderna…", @"モダンガイド…", @"现代版指南…", @"Moderne handleiding…", @"Σύγχρονος οδηγός…", @"Guida moderna…"],
        @"Prepared OCR manuals…": @[@"Aufbereitete OCR-Handbücher…", @"Manuels OCR préparés…", @"Manuales OCR preparados…", @"OCR処理済みマニュアル…", @"已整理的 OCR 手册…", @"Voorbereide OCR-handleidingen…", @"Επεξεργασμένα εγχειρίδια OCR…", @"Manuali OCR elaborati…"],
        @"Original manual (PDF)…": @[@"Originalhandbuch (PDF)…", @"Manuel original (PDF)…", @"Manual original (PDF)…", @"原版マニュアル（PDF）…", @"原版手册（PDF）…", @"Originele handleiding (PDF)…", @"Αρχικό εγχειρίδιο (PDF)…", @"Manuale originale (PDF)…"],
        @"Original addendum (PDF)…": @[@"Originalnachtrag (PDF)…", @"Supplément original (PDF)…", @"Suplemento original (PDF)…", @"原版補足資料（PDF）…", @"原版补充说明（PDF）…", @"Origineel supplement (PDF)…", @"Αρχικό συμπλήρωμα (PDF)…", @"Supplemento originale (PDF)…"],
        @"Choose your original PDF manual": @[@"Originalhandbuch als PDF auswählen", @"Choisir votre manuel PDF original", @"Selecciona tu manual PDF original", @"原版PDFマニュアルを選択", @"选择原版 PDF 手册", @"Kies je originele PDF-handleiding", @"Επιλέξτε το αρχικό εγχειρίδιο PDF", @"Seleziona il manuale PDF originale"],
        @"Zoom out": @[@"Verkleinern", @"Réduire", @"Alejar", @"縮小", @"缩小", @"Verklein", @"Σμίκρυνση", @"Riduci"],
        @"Zoom in": @[@"Vergrößern", @"Agrandir", @"Acercar", @"拡大", @"放大", @"Vergroot", @"Μεγέθυνση", @"Ingrandisci"],
        @"Actual size": @[@"Originalgröße", @"Taille réelle", @"Tamaño real", @"実際のサイズ", @"实际大小", @"Ware grootte", @"Πραγματικό μέγεθος", @"Dimensioni effettive"]
    } retain];
    NSInteger language=host_menu_language();
    if(language==0)return key;
    NSArray *row=translations[key];
    return row && language<=(NSInteger)row.count ? row[language-1] : key;
}
static NSString *application_menu_name(void){
    return [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleDisplayName"]
        ?: NSProcessInfo.processInfo.processName;
}
static void localize_standard_menus(NSMenu *bar){
    NSMenu *application=bar.itemArray.firstObject.submenu;
    NSString *name=application_menu_name();
    for(NSMenuItem *item in application.itemArray){
        SEL action=item.action;
        if(action==@selector(orderFrontStandardAboutPanel:))
            item.title=[NSString stringWithFormat:mr_host_menu_title(@"About %@"),name];
        else if(action==@selector(terminate:))
            item.title=[NSString stringWithFormat:mr_host_menu_title(@"Quit %@"),name];
        else if(action==@selector(hide:))
            item.title=[NSString stringWithFormat:mr_host_menu_title(@"Hide %@"),name];
        else if(action==@selector(hideOtherApplications:))
            item.title=mr_host_menu_title(@"Hide Others");
        else if(action==@selector(unhideAllApplications:))
            item.title=mr_host_menu_title(@"Show All");
        else if(item.submenu && item.submenu==NSApp.servicesMenu)
            item.title=item.submenu.title=mr_host_menu_title(@"Services");
        else if([item.keyEquivalent isEqualToString:@","]){
            if(@available(macOS 13.0,*))item.title=mr_host_menu_title(@"Settings…");
            else item.title=mr_host_menu_title(@"Preferences…");
        }
    }
    NSMenu *windows=NSApp.windowsMenu;
    if(windows){
        windows.title=mr_host_menu_title(@"Window");
        NSInteger index=[bar indexOfItemWithSubmenu:windows];
        if(index>=0)[bar itemAtIndex:index].title=windows.title;
        for(NSMenuItem *item in windows.itemArray){
            SEL action=item.action;
            if(action==@selector(performClose:))item.title=mr_host_menu_title(@"Close");
            else if(action==@selector(performMiniaturize:))item.title=mr_host_menu_title(@"Minimize");
            else if(action==@selector(performZoom:))item.title=mr_host_menu_title(@"Zoom");
            else if(action==@selector(toggleFullScreen:)){
                NSString *key=(NSApp.keyWindow.styleMask & NSWindowStyleMaskFullScreen)?
                    @"Exit Full Screen":@"Enter Full Screen";
                item.title=mr_host_menu_title(key);
            }else if(action==@selector(arrangeInFront:))item.title=mr_host_menu_title(@"Bring All to Front");
            else if([@[@"Move & Resize",@"Center",@"Fill"] containsObject:item.title])
                item.title=mr_host_menu_title(item.title);
        }
    }
}
// Return the actual menu items created through SDL and AppKit during tests.
static void print_native_menu_items(NSMenu *menu,int depth){
    for(NSMenuItem *item in menu.itemArray){
        if(item.isSeparatorItem)continue;
        fprintf(stderr,"[native-menu] depth=%d tag=%ld title=%s\n",depth,(long)item.tag,item.title.UTF8String);
        if(item.submenu)print_native_menu_items(item.submenu,depth+1);
    }
}
static void print_native_menu(NSMenu *bar){
    fprintf(stderr,"[native-menu] host=%ld game=%d\n",(long)host_menu_language(),plat_get_language());
    print_native_menu_items(bar,0);
}
