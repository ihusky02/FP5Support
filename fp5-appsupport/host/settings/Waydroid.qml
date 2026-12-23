import QtQuick 2.0
import Sailfish.Silica 1.0
import Nemo.DBus 2.0
import QtQml 2.2
import io.thp.pyotherside 1.5

Page {
    id: root

    property bool serviceRunning
    property bool waydroidAutostart
    property bool ready: false
    property string uiLang: Qt.locale().name.slice(0, 2).toLowerCase()
    property string serviceStatus: serviceRunning ? (containerFrozen ? tr("statusFrozen") : tr("statusActive")) : tr("statusInactive")
    property string serviceName: "waydroid-session.service"

    readonly property var i18n: ({
        "header": {
            "pl": "Ustawienia Waydroid",
            "de": "Waydroid-Einstellungen",
            "fr": "Paramètres Waydroid",
            "es": "Ajustes de Waydroid",
            "it": "Impostazioni Waydroid",
            "cs": "Nastavení Waydroid",
            "fi": "Waydroid-asetukset",
            "sv": "Waydroid-inställningar",
            "nl": "Waydroid-instellingen",
            "en": "Waydroid settings"
        },
        "autostartTitle": {
            "pl": "Uruchamiaj sesję Waydroid przy starcie",
            "de": "Waydroid-Sitzung beim Start ausführen",
            "fr": "Démarrer Waydroid au démarrage",
            "es": "Iniciar sesión de Waydroid al arrancar",
            "it": "Avvia sessione Waydroid all'avvio",
            "cs": "Spustit Waydroid při startu systému",
            "fi": "Käynnistä Waydroid-istunto käynnistyksessä",
            "sv": "Starta Waydroid-session vid uppstart",
            "nl": "Waydroid-sessie starten bij opstarten",
            "en": "Start Waydroid session on bootup"
        },
        "autostartDesc": {
            "pl": "Gdy ta opcja jest wyłączona, aplikacje Androida nie będą dostępne",
            "de": "Wenn deaktiviert, sind Android-Anwendungen nicht verfügbar",
            "fr": "Si désactivé, vous n'aurez pas accès aux applications Android",
            "es": "Si está desactivado, no tendrás acceso a aplicaciones Android",
            "it": "Se disattivato, le applicazioni Android non saranno disponibili",
            "cs": "Pokud je vypnuto, nebudete mít přístup k aplikacím Android",
            "fi": "Jos pois käytöstä, Android-sovellukset eivät ole käytettävissä",
            "sv": "När detta är av har du inte tillgång till Android-appar",
            "nl": "Wanneer uitgeschakeld zijn Android-apps niet beschikbaar",
            "en": "When this is off, you won't have access to Android applications"
        },
        "daemonHint": {
            "pl": "Uruchamianie lub zatrzymywanie usługi sesji Waydroid.",
            "de": "Waydroid-Sitzungsdienst starten oder stoppen.",
            "fr": "Démarrer ou arrêter le service de session Waydroid.",
            "es": "Iniciar o detener el servicio de sesión de Waydroid.",
            "it": "Avvia o arresta il servizio di sessione Waydroid.",
            "cs": "Spustit nebo zastavit službu relace Waydroid.",
            "fi": "Käynnistä tai pysäytä Waydroid-istuntopalvelu.",
            "sv": "Starta eller stoppa Waydroid-sessionstjänsten.",
            "nl": "Start of stop de Waydroid-sessiedienst.",
            "en": "Start or stop the Waydroid session daemon."
        },
        "statusPrefix": {
            "pl": "Aktualny stan sesji Waydroid",
            "de": "Aktueller Status der Waydroid-Sitzung",
            "fr": "État actuel de la session Waydroid",
            "es": "Estado actual de la sesión de Waydroid",
            "it": "Stato attuale della sessione Waydroid",
            "cs": "Aktuální stav relace Waydroid",
            "fi": "Waydroid-istunnon tila",
            "sv": "Aktuell status för Waydroid-session",
            "nl": "Huidige status van Waydroid-sessie",
            "en": "Waydroid session current status"
        },
        "statusActive": {
            "pl": "aktywna", "de": "aktiv", "fr": "active", "es": "activa",
            "it": "attiva", "cs": "aktivní", "fi": "käynnissä", "sv": "aktiv", "nl": "actief", "en": "active"
        },
        "statusInactive": {
            "pl": "nieaktywna", "de": "inaktiv", "fr": "inactive", "es": "inactiva",
            "it": "inattiva", "cs": "neaktivní", "fi": "pysäytetty", "sv": "inaktiv", "nl": "inactief", "en": "inactive"
        },
        "statusFrozen": {
            "pl": "zamrożona (0% CPU)", "de": "eingefroren (0% CPU)", "fr": "gelée (0% CPU)", "es": "congelada (0% CPU)",
            "it": "congelata (0% CPU)", "cs": "zmrazená (0% CPU)", "fi": "jäädytetty (0% CPU)", "sv": "fryst (0% CPU)", "nl": "bevroren (0% CPU)", "en": "frozen (0% CPU)"
        },
        "freezeTitle": {
            "pl": "Zamroź kontener Waydroid (0% CPU)",
            "de": "Waydroid-Container einfrieren (0% CPU)",
            "fr": "Geler le conteneur Waydroid (0% CPU)",
            "es": "Congelar contenedor Waydroid (0% CPU)",
            "it": "Congela contenitore Waydroid (0% CPU)",
            "cs": "Zmrazit kontejner Waydroid (0% CPU)",
            "fi": "Jäädytä Waydroid-säiliö (0% CPU)",
            "sv": "Frys Waydroid-container (0% CPU)",
            "nl": "Waydroid-container bevriezen (0% CPU)",
            "en": "Freeze Waydroid container (0% CPU)"
        },
        "freezeDesc": {
            "pl": "Wstrzymuje procesy Androida w tle (grafika, czujniki) do 0% CPU, aby oszczędzać baterię bez zamykania aplikacji w pamięci RAM.",
            "de": "Pausiert Android-Hintergrundprozesse (Grafik, Sensoren) auf 0% CPU, um Akku zu sparen, ohne Apps aus dem RAM zu schließen.",
            "fr": "Suspend les processus Android en arrière-plan (graphismes, capteurs) à 0% CPU pour économiser la batterie sans fermer les apps en RAM.",
            "es": "Suspende los procesos de Android en segundo plano (gráficos, sensores) al 0% CPU para ahorrar batería sin cerrar apps en RAM.",
            "it": "Sospende i processi Android in background (grafica, sensori) allo 0% CPU per risparmiare batteria senza chiudere le app in RAM.",
            "cs": "Pozastaví procesy Androidu na pozadí (grafika, senzory) na 0% CPU pro úsporu baterie bez zavření aplikací v RAM.",
            "fi": "Pysäyttää Androidin taustaprosessit (grafiikka, anturit) 0% CPU:hun akun säästämiseksi sulkematta sovelluksia muistista.",
            "sv": "Pausar Androids bakgrundsprocesser (grafik, sensorer) till 0% CPU för att spara batteri utan att stänga appar i RAM.",
            "nl": "Pauzeert Android-achtergrondprocessen (grafisch, sensoren) naar 0% CPU om batterij te besparen zonder apps uit RAM te sluiten.",
            "en": "Suspends background Android processes (graphics, sensors) to 0% CPU to save battery without closing apps in RAM."
        },
        "freezeBusy": {
            "pl": "Zmiana stanu kontenera Waydroid...", "de": "Ändere Waydroid-Containerstatus...",
            "fr": "Changement d'état du conteneur Waydroid...", "es": "Cambiando estado del contenedor Waydroid...",
            "it": "Cambio stato contenitore Waydroid...", "cs": "Změna stavu kontejneru Waydroid...",
            "fi": "Vaihdetaan Waydroid-säiliön tilaa...", "sv": "Ändrar Waydroid-containerstatus...",
            "nl": "Status van Waydroid-container wijzigen...", "en": "Updating Waydroid container state..."
        },
        "freezeMetricsPrefix": {
            "pl": "Kontener Androida: ", "de": "Android-Container: ", "fr": "Conteneur Android : ", "es": "Contenedor Android: ",
            "it": "Contenitore Android: ", "cs": "Kontejner Android: ", "fi": "Android-säiliö: ", "sv": "Android-container: ", "nl": "Android-container: ", "en": "Android container: "
        },
        "freezeProcsUnit": {
            "pl": "proc.", "de": "Proz.", "fr": "proc.", "es": "proc.",
            "it": "proc.", "cs": "proc.", "fi": "pros.", "sv": "proc.", "nl": "proc.", "en": "procs"
        },
        "startBtn": {
            "pl": "Uruchom usługę", "de": "Dienst starten", "fr": "Démarrer", "es": "Iniciar servicio",
            "it": "Avvia servizio", "cs": "Spustit službu", "fi": "Käynnistä palvelu", "sv": "Starta tjänst", "nl": "Dienst starten", "en": "Start daemon"
        },
        "stopBtn": {
            "pl": "Zatrzymaj usługę", "de": "Dienst stoppen", "fr": "Arrêter", "es": "Detener servicio",
            "it": "Arresta servizio", "cs": "Zastavit službu", "fi": "Pysäytä palvelu", "sv": "Stoppa tjänst", "nl": "Dienst stoppen", "en": "Stop daemon"
        },
        "btSection": {
            "pl": "Bluetooth i multimedia (FP5-AppSupport)", "de": "Bluetooth & Medien (FP5-AppSupport)",
            "fr": "Bluetooth et médias (FP5-AppSupport)", "es": "Bluetooth y multimedia (FP5-AppSupport)",
            "it": "Bluetooth e media (FP5-AppSupport)", "cs": "Bluetooth a média (FP5-AppSupport)",
            "fi": "Bluetooth ja media (FP5-AppSupport)", "sv": "Bluetooth och media (FP5-AppSupport)",
            "nl": "Bluetooth en media (FP5-AppSupport)", "en": "Bluetooth & Media (FP5-AppSupport)"
        },
        "btModeLabel": {
            "pl": "Tryb Bluetooth", "de": "Bluetooth-Modus", "fr": "Mode Bluetooth", "es": "Modo Bluetooth",
            "it": "Modalità Bluetooth", "cs": "Režim Bluetooth", "fi": "Bluetooth-tila", "sv": "Bluetooth-läge", "nl": "Bluetooth-modus", "en": "Bluetooth mode"
        },
        "btModeShared": {
            "pl": "Sailfish OS (Współdzielony)", "de": "Sailfish OS (Geteilt)", "fr": "Sailfish OS (Partagé)",
            "es": "Sailfish OS (Compartido)", "it": "Sailfish OS (Condiviso)", "cs": "Sailfish OS (Sdílený)",
            "fi": "Sailfish OS (Jaettu)", "sv": "Sailfish OS (Delat)", "nl": "Sailfish OS (Gedeeld)", "en": "Sailfish OS (Shared)"
        },
        "btModeAndroid": { "en": "Android (Bluetooth 5.2 / BLE)" },
        "btDescAndroid": {
            "pl": "Wyłączny dostęp sprzętowy Bluetooth 5.2 / BLE dla aplikacji Androida (Zepp, zegarki). BlueZ w Sailfish OS jest wstrzymany.",
            "de": "Exklusiver Hardware-Bluetooth 5.2 / BLE-Zugriff für Android-Apps (Zepp, Smartwatches). Sailfish OS BlueZ ist pausiert.",
            "fr": "Bluetooth 5.2 / BLE matériel exclusif pour les applications Android (Zepp, montres). BlueZ de Sailfish OS est mis en pause.",
            "es": "Bluetooth 5.2 / BLE exclusivo por hardware para apps Android (Zepp, relojes). BlueZ de Sailfish OS queda en pausa.",
            "it": "Bluetooth 5.2 / BLE hardware esclusivo per app Android (Zepp, smartwatch). BlueZ di Sailfish OS è in pausa.",
            "cs": "Výhradní hardwarový Bluetooth 5.2 / BLE pro aplikace Android (Zepp, hodinky). Sailfish OS BlueZ je pozastaven.",
            "fi": "Yksinoikeudellinen Bluetooth 5.2 / BLE Android-sovelluksille (Zepp, älykellot). Sailfish OS BlueZ on tauolla.",
            "sv": "Exklusiv hårdvaru-Bluetooth 5.2 / BLE för Android-appar (Zepp, klockor). Sailfish OS BlueZ är pausad.",
            "nl": "Exclusieve hardware Bluetooth 5.2 / BLE voor Android-apps (Zepp, horloges). Sailfish OS BlueZ is gepauzeerd.",
            "en": "Exclusive hardware Bluetooth 5.2 / BLE for Android apps (Zepp, smartwatches). Sailfish OS BlueZ is paused."
        },
        "btDescShared": {
            "pl": "Sailfish OS zarządza Bluetooth (słuchawki, Buds3 Pro, Amazfish oraz sterowanie mediami Androida przez AVRCP).",
            "de": "Sailfish OS verwaltet Bluetooth (Kopfhörer, Buds3 Pro, Amazfish, Android-Mediensteuerung via AVRCP).",
            "fr": "Sailfish OS gère le Bluetooth (écouteurs, Buds3 Pro, Amazfish, contrôles multimédias Android AVRCP).",
            "es": "Sailfish OS gestiona Bluetooth (auriculares, Buds3 Pro, Amazfish y control multimedia AVRCP de Android).",
            "it": "Sailfish OS gestisce il Bluetooth (cuffie, Buds3 Pro, Amazfish e controlli media Android AVRCP).",
            "cs": "Sailfish OS spravuje Bluetooth (sluchátka, Buds3 Pro, Amazfish, ovládání médií Android AVRCP).",
            "fi": "Sailfish OS hallitsee Bluetoothia (kuulokkeet, Buds3 Pro, Amazfish, Android-median AVRCP-ohjaus).",
            "sv": "Sailfish OS hanterar Bluetooth (hörlurar, Buds3 Pro, Amazfish, Android-mediakontroll AVRCP).",
            "nl": "Sailfish OS beheert Bluetooth (koptelefoons, Buds3 Pro, Amazfish, Android-mediabediening AVRCP).",
            "en": "Sailfish OS owns Bluetooth (headphones, Buds3 Pro, Amazfish, Android media AVRCP)."
        },
        "btConnecting": {
            "pl": "Łączenie z usługą Bluetooth FP5...", "de": "Verbinde mit FP5 Bluetooth-Brücke...",
            "fr": "Connexion au pont Bluetooth FP5...", "es": "Conectando con el puente Bluetooth FP5...",
            "it": "Connessione al bridge Bluetooth FP5...", "cs": "Připojování k můstku Bluetooth FP5...",
            "fi": "Yhdistetään FP5 Bluetooth-siltaan...", "sv": "Ansluter till FP5 Bluetooth-brygga...",
            "nl": "Verbinden met FP5 Bluetooth-brug...", "en": "Connecting to FP5 Bluetooth bridge..."
        },
        "btNotRunning": {
            "pl": "Usługa Bluetooth FP5 (fp5-appsupport-btd) nie jest uruchomiona.",
            "de": "FP5 Bluetooth-Brücke (fp5-appsupport-btd) läuft nicht.",
            "fr": "Le pont Bluetooth FP5 (fp5-appsupport-btd) n'est pas actif.",
            "es": "El puente Bluetooth FP5 (fp5-appsupport-btd) no está en ejecución.",
            "it": "Il bridge Bluetooth FP5 (fp5-appsupport-btd) non è attivo.",
            "cs": "Můstek Bluetooth FP5 (fp5-appsupport-btd) neběží.",
            "fi": "FP5 Bluetooth-silta (fp5-appsupport-btd) ei ole käynnissä.",
            "sv": "FP5 Bluetooth-brygga (fp5-appsupport-btd) körs inte.",
            "nl": "FP5 Bluetooth-brug (fp5-appsupport-btd) draait niet.",
            "en": "FP5 Bluetooth bridge (fp5-appsupport-btd) is not running."
        },
        "btSwitching": {
            "pl": "Przełączanie modułu radiowego Bluetooth...", "de": "Wechsle Bluetooth-Funksteuerung...",
            "fr": "Basculement de la radio Bluetooth...", "es": "Cambiando el control de la radio Bluetooth...",
            "it": "Cambio proprietà radio Bluetooth...", "cs": "Přepínání řízení rádia Bluetooth...",
            "fi": "Vaihdetaan Bluetooth-radion omistajuutta...", "sv": "Växlar Bluetooth-radions ägarskap...",
            "nl": "Bluetooth-radio omschakelen...", "en": "Switching Bluetooth radio ownership..."
        },
        "btActivePrefix": {
            "pl": "Aktywny: ", "de": "Aktiv: ", "fr": "Actif : ", "es": "Activo: ",
            "it": "Attivo: ", "cs": "Aktivní: ", "fi": "Aktiivinen: ", "sv": "Aktiv: ", "nl": "Actief: ", "en": "Active: "
        },
        "btAndroidShort": {
            "pl": "Android (wyłączny HCI)", "de": "Android (exklusives HCI)", "fr": "Android (HCI exclusif)",
            "es": "Android (HCI exclusivo)", "it": "Android (HCI esclusivo)", "cs": "Android (výhradní HCI)",
            "fi": "Android (yksinoikeus-HCI)", "sv": "Android (exklusiv HCI)", "nl": "Android (exclusieve HCI)", "en": "Android (Exclusive HCI)"
        },
        "btRadioOn": {
            "pl": "Radio WŁ.", "de": "Funk EIN", "fr": "Radio ON", "es": "Radio ENC.",
            "it": "Radio ON", "cs": "Rádio ZAP", "fi": "Radio PÄÄLLÄ", "sv": "Radio PÅ", "nl": "Radio AAN", "en": "Radio ON"
        },
        "btRadioOff": {
            "pl": "Radio WYŁ.", "de": "Funk AUS", "fr": "Radio OFF", "es": "Radio APAG.",
            "it": "Radio OFF", "cs": "Rádio VYP", "fi": "Radio POIS", "sv": "Radio AV", "nl": "Radio UIT", "en": "Radio OFF"
        },
        "mediaTitle": {
            "pl": "Steruj multimediami Android ze słuchawek", "de": "Android-Medien über Kopfhörer steuern",
            "fr": "Contrôler les médias Android au casque", "es": "Controlar multimedia Android con auriculares",
            "it": "Controlla media Android dalle cuffie", "cs": "Ovládat média Android ze sluchátek",
            "fi": "Ohjaa Android-mediaa kuulokkeilla", "sv": "Styr Android-media från hörlurar",
            "nl": "Android-media bedienen via koptelefoon", "en": "Control Android media from headphones"
        },
        "mediaDesc": {
            "pl": "Przekierowuj przyciski słuchawek (AVRCP) oraz sterowanie na ekranie blokady Sailfish do YouTube Music, Spotify i innych aplikacji Androida",
            "de": "Leitet Kopfhörertasten (AVRCP) und Sailfish-Sperrbildschirmsteuerung an YouTube Music, Spotify und andere Android-Apps weiter",
            "fr": "Redirige les boutons du casque (AVRCP) et l'écran de verrouillage Sailfish vers YouTube Music, Spotify et les apps Android",
            "es": "Envía los botones de auriculares (AVRCP) y los controles de pantalla de bloqueo Sailfish a YouTube Music, Spotify y apps Android",
            "it": "Inoltra i pulsanti delle cuffie (AVRCP) e i controlli della schermata di blocco Sailfish a YouTube Music, Spotify e app Android",
            "cs": "Směruje tlačítka sluchátek (AVRCP) a ovládání na zamykací obrazovce Sailfish do YouTube Music, Spotify a aplikací Android",
            "fi": "Ohjaa kuulokepainikkeet (AVRCP) ja Sailfishin lukitusnäytön säätimet YouTube Musiciin, Spotifyyn ja Android-sovelluksiin",
            "sv": "Skickar hörlursknappar (AVRCP) och Sailfish låsskärmskontroller till YouTube Music, Spotify och Android-appar",
            "nl": "Stuurt koptelefoonknoppen (AVRCP) en Sailfish-vergrendelschermbediening door naar YouTube Music, Spotify en Android-apps",
            "en": "Route Bluetooth headphone buttons (AVRCP) & Sailfish lockscreen controls to YouTube Music, Spotify, and Android apps"
        },
        "appsSection": {
            "pl": "Aplikacje", "de": "Anwendungen", "fr": "Applications", "es": "Aplicaciones",
            "it": "Applicazioni", "cs": "Aplikace", "fi": "Sovellukset", "sv": "Appar", "nl": "Apps", "en": "Apps"
        },
        "appsDesc": {
            "pl": "Powiadomienia aplikacji zainstalowanych przez użytkownika (kółko podświetlone = włączone, szare = wyłączone).",
            "de": "Benachrichtigungen für benutzerinstallierte Apps (leuchtender Kreis = aktiviert, grau = deaktiviert).",
            "fr": "Notifications des applications installées par l'utilisateur (cercle lumineux = activé, gris = désactivé).",
            "es": "Notificaciones de aplicaciones instaladas por el usuario (círculo iluminado = activado, gris = desactivado).",
            "it": "Notifiche delle app installate dall'utente (cerchio illuminato = attive, grigio = disattivate).",
            "cs": "Oznámení uživatelem nainstalovaných aplikací (svítící kroužek = zapnuto, šedý = vypnuto).",
            "fi": "Käyttäjän asentamien sovellusten ilmoitukset (korostettu ympyrä = käytössä, harmaa = pois käytöstä).",
            "sv": "Aviseringar från användarinstallerade appar (upplyst cirkel = på, grå = av).",
            "nl": "Meldingen van door gebruiker geïnstalleerde apps (verlichte cirkel = aan, grijs = uit).",
            "en": "Notifications for user-installed Android apps (glowing circle = enabled, grey = disabled)."
        },
        "appsLoading": {
            "pl": "Wczytywanie listy aplikacji...", "de": "App-Liste wird geladen...", "fr": "Chargement des applications...",
            "es": "Cargando lista de aplicaciones...", "it": "Caricamento elenco app...", "cs": "Načítání seznamu aplikací...",
            "fi": "Ladataan sovellusluetteloa...", "sv": "Läser in applista...", "nl": "Apps laden...", "en": "Loading app list..."
        },
        "appsEmpty": {
            "pl": "Brak zainstalowanych aplikacji użytkownika (uruchom Waydroid, aby odświeżyć).",
            "de": "Keine benutzerinstallierten Apps gefunden (Waydroid starten zum Aktualisieren).",
            "fr": "Aucune application utilisateur installée (démarrez Waydroid pour actualiser).",
            "es": "No hay aplicaciones de usuario instaladas (inicia Waydroid para actualizar).",
            "it": "Nessuna app utente installata (avvia Waydroid per aggiornare).",
            "cs": "Žádné uživatelské aplikace (spusťte Waydroid pro obnovení).",
            "fi": "Ei käyttäjän asentamia sovelluksia (käynnistä Waydroid päivittääksesi).",
            "sv": "Inga användarinstallerade appar hittades (starta Waydroid för att uppdatera).",
            "nl": "Geen door gebruiker geïnstalleerde apps (start Waydroid om te vernieuwen).",
            "en": "No user-installed Android apps found (start Waydroid to refresh)."
        },
        "notifNotRunning": {
            "pl": "Usługa powiadomień (fp5-appsupport-notifd) nie odpowiada.",
            "de": "Benachrichtigungsdienst (fp5-appsupport-notifd) antwortet nicht.",
            "fr": "Le service de notifications (fp5-appsupport-notifd) ne répond pas.",
            "es": "El servicio de notificaciones (fp5-appsupport-notifd) no responde.",
            "it": "Il servizio notifiche (fp5-appsupport-notifd) non risponde.",
            "cs": "Služba oznámení (fp5-appsupport-notifd) neodpovídá.",
            "fi": "Ilmoituspalvelu (fp5-appsupport-notifd) ei vastaa.",
            "sv": "Aviseringstjänsten (fp5-appsupport-notifd) svarar inte.",
            "nl": "Meldingsdienst (fp5-appsupport-notifd) reageert niet.",
            "en": "Notification service (fp5-appsupport-notifd) is not responding."
        },
        "enabled": {
            "pl": "Włączone", "de": "Ein", "fr": "Activé", "es": "Activado", "it": "Attivo",
            "cs": "Zapnuto", "fi": "Päällä", "sv": "På", "nl": "Aan", "en": "Enabled"
        },
        "disabled": {
            "pl": "Wyłączone", "de": "Aus", "fr": "Désactivé", "es": "Desactivado", "it": "Disattivo",
            "cs": "Vypnuto", "fi": "Pois", "sv": "Av", "nl": "Uit", "en": "Disabled"
        }
    })

    function tr(key) {
        var e = i18n[key]
        if (!e) return key
        return e[uiLang] || e["en"]
    }

    property bool btBridgeReady: false
    property bool btBridgeAvailable: false
    property bool btSwitching: false
    property bool btSyncing: false
    property string btMode: "shared"
    property bool btPowered: false
    property string btAdapterMac: ""
    property bool androidMediaControl: true
    property bool appsLoading: false
    property bool appsAvailable: true
    property bool containerFrozen: false
    property bool containerActive: false
    property bool freezeBusy: false
    property int containerProcs: 0
    property int containerMemMb: 0
    property string freezeError: ""

    function applyFreezeStatus(st) {
        if (!st) return
        containerFrozen = !!st.frozen
        containerActive = !!st.running
        freezeBusy = !!st.busy
        containerProcs = st.procs ? Number(st.procs) : 0
        containerMemMb = st.memMb ? Number(st.memMb) : 0
        freezeError = st.error ? String(st.error) : ""
    }

    function refreshFreezeStatus() {
        if (!btBridgeReady || freezeBusy) return
        fp5Py.call("fp5_bt_settings.get_freeze_status", [], function(st) {
            root.applyFreezeStatus(st)
        })
    }

    ListModel {
        id: androidAppsModel
    }

    function loadUserApps() {
        if (!btBridgeReady) return
        appsLoading = true
        fp5Py.call("fp5_bt_settings.list_user_apps", [], function(res) {
            appsLoading = false
            androidAppsModel.clear()
            if (!res || !res.ok) {
                appsAvailable = false
                return
            }
            appsAvailable = true
            var list = res.apps || []
            for (var i = 0; i < list.length; i++) {
                var a = list[i]
                androidAppsModel.append({
                    "pkg": String(a.pkg || ""),
                    "name": String(a.name || a.pkg || ""),
                    "icon": String(a.icon || ""),
                    "notifEnabled": !!a.enabled
                })
            }
        })
    }

    function applyBtStatus(st) {
        if (!st) return
        btSyncing = true
        btBridgeAvailable = !!st.bridgeAvailable
        btSwitching = !!st.switching
        btMode = st.mode ? st.mode : "shared"
        btPowered = !!st.powered
        btAdapterMac = st.adapterMac ? st.adapterMac : ""
        if (st.androidMediaControl !== undefined) {
            androidMediaControl = !!st.androidMediaControl
        }
        btModeCombo.currentIndex = (btMode === "android") ? 1 : 0
        btSyncing = false
    }

    Python {
        id: fp5Py
        Component.onCompleted: {
            addImportPath("/usr/share/waydroid/settings")
            setHandler("btStatusChanged", function(st) {
                root.applyBtStatus(st)
            })
            setHandler("freezeStatusChanged", function(st) {
                root.applyFreezeStatus(st)
            })
            importModule("fp5_bt_settings", function() {
                root.btBridgeReady = true
                call("fp5_bt_settings.get_status", [], function(st) {
                    root.applyBtStatus(st)
                })
                root.refreshFreezeStatus()
                root.loadUserApps()
            })
        }
        onError: {
            console.log("FP5 BT settings backend error:", traceback)
        }
    }

    DBusInterface {
        id: waydroidSessionService

        bus: DBus.SessionBus
        service: "org.freedesktop.systemd1"
        iface: "org.freedesktop.systemd1.Unit"
        signalsEnabled: true

        function updateProperties() {
            if (path !== "") {
                var s = waydroidSessionService.getProperty("ActiveState")
                root.serviceRunning = (s === "active")
            } else {
                root.serviceRunning = false
            }
        }
        onPathChanged: updateProperties()
    }

    DBusInterface {
        id: manager

        bus: DBus.SessionBus
        service: "org.freedesktop.systemd1"
        path: "/org/freedesktop/systemd1"
        iface: "org.freedesktop.systemd1.Manager"
        signalsEnabled: true

        signal unitNew(string name)
        signal unitFilesChanged()

        onUnitFilesChanged: {
            updateAutostart()
        }

        Component.onCompleted: {
            updatePath()
            updateAutostart()
        }
        function updateAutostart() {
            manager.typedCall("GetUnitFileState", [{"type": "s", "value": serviceName}],
                              function(state) {
                                  if (state !== "disabled" && state !== "invalid") {
                                      root.waydroidAutostart = true
                                  } else {
                                      root.waydroidAutostart = false
                                      root.serviceRunning = false
                                  }
                              },
                              function() {
                                  root.waydroidAutostart = false
                                  root.serviceRunning = false
                              })
        }

        function setAutostart(isAutostart) {
            if (isAutostart)
                enableWaydroidUnit()
            else
                disableWaydroidUnit()
        }

        function enableWaydroidUnit() {
            manager.typedCall("EnableUnitFiles", [{"type": "as", "value": [serviceName]},
                                                  {"type": "b", "value": false},
                                                  {"type": "b", "value": false}],
                              function() {
                                  root.waydroidAutostart = true
                              },
                              function() {
                                  console.log("Enabling error")
                              })
        }

        function disableWaydroidUnit() {
            manager.typedCall("DisableUnitFiles", [{"type": "as", "value": [serviceName]},
                                                   {"type": "b", "value": false}],
                              function() {
                                  root.waydroidAutostart = false
                              },
                              function() {
                                  console.log("Disabling error")
                              })
        }

        function startWaydroidUnit() {
            manager.typedCall("StartUnit", [{"type": "s", "value": serviceName},
                                            {"type": "s", "value": "fail"}],
                              function() {
                                  waydroidSessionService.updateProperties()
                                  runningUpdateTimer.start()
                              },
                              function() {
                                  console.log("job started failure")
                              })
        }

        function stopWaydroidUnit() {
            manager.typedCall("StopUnit", [{"type": "s", "value": serviceName},
                                           {"type": "s", "value": "replace"}],
                              function() {
                                  waydroidSessionService.updateProperties()
                                  runningUpdateTimer.start()
                              },
                              function() {
                                  console.log("job stopped failure")
                              })
        }

        function updatePath() {
            manager.typedCall("LoadUnit", [{"type": "s", "value": serviceName}])
            manager.typedCall("GetUnit", [{"type": "s", "value": serviceName}], function(unit) {
                waydroidSessionService.path = unit
            }, function() {
                waydroidSessionService.path = ""
            })
        }
    }

    Timer {
        id: runningUpdateTimer
        interval: 6000
        running: root.status === PageStatus.Active
        repeat: true
        onTriggered: {
            waydroidSessionService.updateProperties()
            if (root.btBridgeReady && !root.btSwitching) {
                fp5Py.call("fp5_bt_settings.get_status", [], function(st) {
                    root.applyBtStatus(st)
                })
            }
            root.refreshFreezeStatus()
        }
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: content.height + Theme.paddingLarge
        width: parent.width

        VerticalScrollDecorator {}

        Column {
            id: content
            width: parent.width

            PageHeader {
                id: header
                title: root.tr("header")
            }

            TextSwitch {
                id: autostart
                text: root.tr("autostartTitle")
                description: root.tr("autostartDesc")
                enabled: root.ready
                automaticCheck: false
                checked: root.waydroidAutostart
                onClicked: {
                    manager.setAutostart(!checked)
                }
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                text: root.tr("daemonHint")
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryHighlightColor
            }

            Label {
                id: waydroidSystemdStatus
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                text: root.tr("statusPrefix") + " — " + root.serviceStatus
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryHighlightColor
            }

            Item {
                width: 1
                height: Theme.paddingLarge
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Theme.paddingLarge

                Button {
                    enabled: root.ready && (!root.serviceRunning)
                    text: root.tr("startBtn")
                    width: (content.width - 2 * Theme.horizontalPageMargin - parent.spacing) / 2
                    onClicked: manager.startWaydroidUnit()
                }

                Button {
                    enabled: root.ready && (root.serviceRunning)
                    text: root.tr("stopBtn")
                    width: (content.width - 2 * Theme.horizontalPageMargin - parent.spacing) / 2
                    onClicked: manager.stopWaydroidUnit()
                }
            }

            Item {
                width: 1
                height: Theme.paddingMedium
            }

            TextSwitch {
                id: freezeSwitch
                text: root.tr("freezeTitle")
                description: root.tr("freezeDesc")
                enabled: root.btBridgeReady && root.containerActive && !root.freezeBusy
                automaticCheck: false
                checked: root.containerFrozen
                onClicked: {
                    root.freezeBusy = true
                    fp5Py.call("fp5_bt_settings.set_container_frozen", [!checked], function() {})
                }
            }

            Row {
                visible: root.btBridgeReady && (root.containerActive || root.freezeBusy || root.freezeError.length > 0)
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                spacing: Theme.paddingMedium

                BusyIndicator {
                    size: BusyIndicatorSize.ExtraSmall
                    running: root.freezeBusy
                    visible: root.freezeBusy
                    anchors.verticalCenter: parent.verticalCenter
                }

                Label {
                    width: parent.width - (root.freezeBusy ? Theme.iconSizeExtraSmall + Theme.paddingMedium : 0)
                    wrapMode: Text.Wrap
                    font.pixelSize: Theme.fontSizeExtraSmall
                    color: root.freezeError.length > 0 ? Theme.errorColor : Theme.secondaryHighlightColor
                    text: {
                        if (root.freezeBusy) return root.tr("freezeBusy")
                        if (root.freezeError.length > 0) return root.freezeError
                        var stateStr = root.containerFrozen ? root.tr("statusFrozen") : root.tr("statusActive")
                        var details = ""
                        if (root.containerProcs > 0) {
                            details = " • " + root.containerProcs + " " + root.tr("freezeProcsUnit")
                            if (root.containerMemMb > 0) {
                                details += " • " + root.containerMemMb + " MB"
                            }
                        }
                        return root.tr("freezeMetricsPrefix") + stateStr + details
                    }
                }
            }

            // --- FP5-AppSupport Bluetooth & Media Bridge Controls ---
            SectionHeader {
                text: root.tr("btSection")
            }

            ComboBox {
                id: btModeCombo
                width: parent.width
                label: root.tr("btModeLabel")
                enabled: root.btBridgeReady && root.btBridgeAvailable && !root.btSwitching
                description: (root.btMode === "android")
                             ? root.tr("btDescAndroid")
                             : root.tr("btDescShared")
                menu: ContextMenu {
                    MenuItem {
                        text: root.tr("btModeShared")
                        onClicked: {
                            if (!root.btSyncing && root.btMode !== "shared") {
                                root.btSwitching = true
                                fp5Py.call("fp5_bt_settings.set_bt_mode", ["sailfish"], function() {})
                            }
                        }
                    }
                    MenuItem {
                        text: root.tr("btModeAndroid")
                        onClicked: {
                            if (!root.btSyncing && root.btMode !== "android") {
                                root.btSwitching = true
                                fp5Py.call("fp5_bt_settings.set_bt_mode", ["android"], function() {})
                            }
                        }
                    }
                }
            }

            Row {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                spacing: Theme.paddingMedium

                BusyIndicator {
                    size: BusyIndicatorSize.ExtraSmall
                    running: root.btSwitching
                    visible: root.btSwitching
                    anchors.verticalCenter: parent.verticalCenter
                }

                Label {
                    width: parent.width - (root.btSwitching ? Theme.iconSizeExtraSmall + Theme.paddingMedium : 0)
                    wrapMode: Text.Wrap
                    font.pixelSize: Theme.fontSizeExtraSmall
                    color: root.btBridgeAvailable ? Theme.secondaryHighlightColor : Theme.errorColor
                    text: {
                        if (!root.btBridgeReady) return root.tr("btConnecting")
                        if (!root.btBridgeAvailable) return root.tr("btNotRunning")
                        if (root.btSwitching) return root.tr("btSwitching")
                        var modeStr = (root.btMode === "android") ? root.tr("btAndroidShort") : root.tr("btModeShared")
                        var pwrStr = root.btPowered ? root.tr("btRadioOn") : root.tr("btRadioOff")
                        var macStr = root.btAdapterMac.length > 0 ? (" • " + root.btAdapterMac) : ""
                        return root.tr("btActivePrefix") + modeStr + " • " + pwrStr + macStr
                    }
                }
            }

            Item {
                width: 1
                height: Theme.paddingMedium
            }

            TextSwitch {
                id: mediaBridgeSwitch
                text: root.tr("mediaTitle")
                description: root.tr("mediaDesc")
                enabled: root.btBridgeReady
                automaticCheck: false
                checked: root.androidMediaControl
                onClicked: {
                    fp5Py.call("fp5_bt_settings.set_android_media_control", [!checked], function(st) {
                        root.applyBtStatus(st)
                    })
                }
            }

            // --- Per-App Android Notifications ---
            SectionHeader {
                text: root.tr("appsSection")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeExtraSmall
                color: Theme.secondaryHighlightColor
                text: root.tr("appsDesc")
            }

            Item {
                width: 1
                height: Theme.paddingSmall
            }

            Row {
                visible: root.appsLoading
                x: Theme.horizontalPageMargin
                spacing: Theme.paddingMedium

                BusyIndicator {
                    size: BusyIndicatorSize.Small
                    running: root.appsLoading
                    anchors.verticalCenter: parent.verticalCenter
                }

                Label {
                    text: root.tr("appsLoading")
                    font.pixelSize: Theme.fontSizeSmall
                    color: Theme.secondaryColor
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            Label {
                visible: !root.appsLoading && androidAppsModel.count === 0
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.secondaryColor
                text: root.appsAvailable
                      ? root.tr("appsEmpty")
                      : root.tr("notifNotRunning")
            }

            Repeater {
                model: androidAppsModel

                delegate: BackgroundItem {
                    id: appRow
                    width: content.width
                    height: Theme.itemSizeMedium

                    onClicked: {
                        var idx = index
                        var targetPkg = model.pkg
                        var nextVal = !model.notifEnabled
                        androidAppsModel.setProperty(idx, "notifEnabled", nextVal)
                        fp5Py.call("fp5_bt_settings.set_app_notifications", [targetPkg, nextVal], function(res) {
                            if (!res || !res.ok) {
                                androidAppsModel.setProperty(idx, "notifEnabled", !nextVal)
                            }
                        })
                    }

                    Row {
                        anchors {
                            left: parent.left
                            right: parent.right
                            verticalCenter: parent.verticalCenter
                            leftMargin: Theme.horizontalPageMargin
                            rightMargin: Theme.horizontalPageMargin
                        }
                        spacing: Theme.paddingMedium

                        // Left notification toggle circle: glowing highlight when enabled, dimmed grey when disabled
                        Item {
                            width: Theme.iconSizeSmall
                            height: Theme.iconSizeSmall
                            anchors.verticalCenter: parent.verticalCenter

                            // Subtle outer glow when enabled
                            Rectangle {
                                anchors.centerIn: parent
                                width: parent.width
                                height: width
                                radius: width / 2
                                color: model.notifEnabled
                                       ? Theme.rgba(Theme.highlightColor, 0.28)
                                       : "#18808080"
                                border.width: 2
                                border.color: model.notifEnabled
                                              ? Theme.highlightColor
                                              : "#557A7A7A"

                                Rectangle {
                                    anchors.centerIn: parent
                                    width: parent.width * 0.52
                                    height: width
                                    radius: width / 2
                                    color: model.notifEnabled
                                           ? Theme.highlightColor
                                           : "#447A7A7A"
                                    opacity: model.notifEnabled ? 1.0 : 0.45
                                }
                            }
                        }

                        // Optional Android app icon
                        Image {
                            visible: model.icon.length > 0
                            width: Theme.iconSizeMedium * 0.72
                            height: width
                            source: model.icon.length > 0 ? ("file://" + model.icon) : ""
                            sourceSize.width: width
                            sourceSize.height: height
                            smooth: true
                            opacity: model.notifEnabled ? 1.0 : 0.45
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Label {
                            width: parent.width
                                   - Theme.iconSizeSmall
                                   - (model.icon.length > 0 ? (Theme.iconSizeMedium * 0.72 + Theme.paddingMedium) : 0)
                                   - statusLbl.implicitWidth
                                   - Theme.paddingMedium * 2
                            text: model.name
                            truncationMode: TruncationMode.Fade
                            font.pixelSize: Theme.fontSizeMedium
                            color: model.notifEnabled
                                   ? (appRow.highlighted ? Theme.highlightColor : Theme.primaryColor)
                                   : Theme.rgba(Theme.secondaryColor, 0.55)
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Label {
                            id: statusLbl
                            text: model.notifEnabled ? root.tr("enabled") : root.tr("disabled")
                            font.pixelSize: Theme.fontSizeExtraSmall
                            color: model.notifEnabled ? Theme.highlightColor : Theme.rgba(Theme.secondaryColor, 0.45)
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                }
            }
        }
    }

    Component.onCompleted: {
        ready = true
        manager.call("Reload")
    }
}
