// gFM Core – Texte der Plugin-Fenster in 10 Sprachen (seit 0.15.0)
//
// Reihenfolge je Zeile: de, en, fr, es, it, nl, pt (Portugal, wie die Website), pl, cs, tr.
// %1, %2 werden vom Aufrufer ersetzt. Neue Schlüssel immer in allen Sprachen eintragen (Unit-Test prüft das).
#include <cstring>
#include <string>
#include <vector>

#include "core/settings.h"

namespace gfm::i18n {
namespace {

constexpr int kLangs = 10;

struct Entry {
    const char* key;
    const char* t[kLangs];
};

// clang-format off
const Entry kTable[] = {
    {"appconfig", {
        "Kostenloses Open-Source-Plugin für FileMaker: E-Rechnung, PDF, Mail und mehr. gofilemaker.de/plugins/gfm-core",
        "Free open-source plug-in for FileMaker: e-invoicing, PDF, mail and more. gofilemaker.de/plugins/gfm-core",
        "Plug-in open source gratuit pour FileMaker : facture électronique, PDF, e-mail et plus. gofilemaker.de/plugins/gfm-core",
        "Plug-in gratuito de código abierto para FileMaker: factura electrónica, PDF, correo y más. gofilemaker.de/plugins/gfm-core",
        "Plug-in gratuito open source per FileMaker: fattura elettronica, PDF, e-mail e altro. gofilemaker.de/plugins/gfm-core",
        "Gratis open-source plug-in voor FileMaker: e-facturatie, PDF, e-mail en meer. gofilemaker.de/plugins/gfm-core",
        "Plug-in gratuito e de código aberto para FileMaker: fatura eletrónica, PDF, e-mail e mais. gofilemaker.de/plugins/gfm-core",
        "Darmowy plug-in open source dla FileMaker: e-faktury, PDF, poczta i więcej. gofilemaker.de/plugins/gfm-core",
        "Bezplatný open-source plug-in pro FileMaker: e-faktury, PDF, e-mail a další. gofilemaker.de/plugins/gfm-core",
        "FileMaker için ücretsiz, açık kaynaklı eklenti: e-fatura, PDF, e-posta ve daha fazlası. gofilemaker.de/plugins/gfm-core"}},
    {"tagline", {
        "Kostenloses Open-Source-Plugin für FileMaker", "Free open-source plug-in for FileMaker",
        "Plug-in open source gratuit pour FileMaker", "Plug-in gratuito de código abierto para FileMaker",
        "Plug-in gratuito open source per FileMaker", "Gratis open-source plug-in voor FileMaker",
        "Plug-in gratuito e de código aberto para FileMaker", "Darmowy plug-in open source dla FileMaker",
        "Bezplatný open-source plug-in pro FileMaker", "FileMaker için ücretsiz, açık kaynaklı eklenti"}},
    {"cancel", {"Abbrechen", "Cancel", "Annuler", "Cancelar", "Annulla", "Annuleren", "Cancelar", "Anuluj", "Zrušit", "İptal"}},
    {"close", {"Schließen", "Close", "Fermer", "Cerrar", "Chiudi", "Sluiten", "Fechar", "Zamknij", "Zavřít", "Kapat"}},
    {"done", {"Fertig", "Done", "Terminé", "Listo", "Fine", "Gereed", "Concluído", "Gotowe", "Hotovo", "Bitti"}},
    // Scanner-Fenster unter macOS (Scan.SelectDevice, Scan.Panel); unter Windows zeigt das System eigene Dialoge
    {"scan.pick.title", {"Scanner auswählen", "Select scanner", "Choisir un scanner", "Seleccionar escáner", "Seleziona scanner",
        "Scanner kiezen", "Selecionar digitalizador", "Wybierz skaner", "Vybrat skener", "Tarayıcı seç"}},
    {"scan.choose", {"Auswählen", "Select", "Choisir", "Seleccionar", "Seleziona", "Kiezen", "Selecionar", "Wybierz", "Vybrat", "Seç"}},
    {"scan.title", {"Scannen", "Scan", "Numériser", "Escanear", "Scansione", "Scannen", "Digitalizar", "Skanowanie", "Skenování", "Tarama"}},
    {"delete", {"Löschen", "Delete", "Supprimer", "Eliminar", "Elimina", "Verwijderen", "Eliminar", "Usuń", "Smazat", "Sil"}},
    {"tab.info", {"Info", "About", "Informations", "Información", "Informazioni", "Info", "Informações", "Informacje", "Informace", "Bilgi"}},
    {"tab.settings", {"Einstellungen", "Settings", "Réglages", "Ajustes", "Impostazioni", "Instellingen", "Definições", "Ustawienia", "Nastavení", "Ayarlar"}},

    {"info.version", {"Version", "Version", "Version", "Versión", "Versione", "Versie", "Versão", "Wersja", "Verze", "Sürüm"}},
    {"info.platform", {"Plattform", "Platform", "Plate-forme", "Plataforma", "Piattaforma", "Platform", "Plataforma", "Platforma", "Platforma", "Platform"}},
    {"info.filemaker", {"FileMaker", "FileMaker", "FileMaker", "FileMaker", "FileMaker", "FileMaker", "FileMaker", "FileMaker", "FileMaker", "FileMaker"}},
    {"info.signature", {"Signatur", "Signature", "Signature", "Firma", "Firma", "Handtekening", "Assinatura", "Podpis", "Podpis", "İmza"}},
    {"info.license", {"Lizenz", "License", "Licence", "Licencia", "Licenza", "Licentie", "Licença", "Licencja", "Licence", "Lisans"}},
    {"info.functions", {"Funktionen", "Functions", "Fonctions", "Funciones", "Funzioni", "Functies", "Funções", "Funkcje", "Funkce", "Fonksiyonlar"}},
    {"info.functions.value", {"%1 in %2 Modulen", "%1 in %2 modules", "%1 dans %2 modules", "%1 en %2 módulos", "%1 in %2 moduli",
        "%1 in %2 modules", "%1 em %2 módulos", "%1 w %2 modułach", "%1 v %2 modulech", "%2 modülde %1"}},
    {"info.engines", {"Engines", "Engines", "Moteurs", "Motores", "Engine", "Engines", "Motores", "Silniki", "Enginy", "Engine'ler"}},
    {"engine.present", {"vorhanden", "available", "présent", "disponible", "disponibile", "aanwezig", "disponível", "dostępny", "k dispozici", "mevcut"}},
    {"engine.missing", {"fehlt", "missing", "absent", "no disponible", "mancante", "ontbreekt", "em falta", "brak", "chybí", "eksik"}},

    {"sig.notarized", {"Developer ID, von Apple notarisiert", "Developer ID, notarized by Apple", "Developer ID, notarisé par Apple",
        "Developer ID, notarizado por Apple", "Developer ID, notarizzato da Apple", "Developer ID, genotariseerd door Apple",
        "Developer ID, notarizado pela Apple", "Developer ID, notaryzowany przez Apple", "Developer ID, notarizováno společností Apple",
        "Developer ID, Apple noter onaylı"}},
    {"sig.developerId", {"Developer ID, nicht notarisiert", "Developer ID, not notarized", "Developer ID, non notarisé",
        "Developer ID, sin notarizar", "Developer ID, non notarizzato", "Developer ID, niet genotariseerd", "Developer ID, não notarizado",
        "Developer ID, bez notaryzacji", "Developer ID, bez notarizace", "Developer ID, noter onaysız"}},
    {"sig.signed", {"signiert", "signed", "signé", "firmado", "firmato", "ondertekend", "assinado", "podpisany", "podepsáno", "imzalı"}},
    {"sig.adhoc", {"ad hoc signiert", "ad-hoc signed", "signé ad hoc", "firmado ad hoc", "firmato ad hoc", "ad-hoc ondertekend",
        "assinado ad hoc", "podpisany ad hoc", "podepsáno ad hoc", "ad hoc imzalı"}},
    {"sig.unsigned", {"nicht signiert", "not signed", "non signé", "sin firmar", "non firmato", "niet ondertekend", "não assinado",
        "niepodpisany", "nepodepsáno", "imzasız"}},
    {"sig.invalid", {"Signatur ungültig", "invalid signature", "signature non valide", "firma no válida", "firma non valida",
        "ongeldige handtekening", "assinatura inválida", "nieprawidłowy podpis", "neplatný podpis", "geçersiz imza"}},
    {"sig.unknown", {"unbekannt", "unknown", "inconnue", "desconocida", "sconosciuta", "onbekend", "desconhecida", "nieznany", "neznámý", "bilinmiyor"}},

    {"link.plugin", {"Plugin-Seite", "Plug-in page", "Page du plug-in", "Página del plug-in", "Pagina del plug-in", "Plug-inpagina",
        "Página do plug-in", "Strona plug-inu", "Stránka plug-inu", "Eklenti sayfası"}},
    {"link.docs", {"Dokumentation", "Documentation", "Documentation", "Documentación", "Documentazione", "Documentatie", "Documentação",
        "Dokumentacja", "Dokumentace", "Belgeler"}},
    {"link.reference", {"Funktionsreferenz", "Function reference", "Référence des fonctions", "Referencia de funciones",
        "Riferimento delle funzioni", "Functiereferentie", "Referência de funções", "Referencja funkcji", "Reference funkcí", "Fonksiyon başvurusu"}},
    {"link.github", {"GitHub", "GitHub", "GitHub", "GitHub", "GitHub", "GitHub", "GitHub", "GitHub", "GitHub", "GitHub"}},
    {"copy", {"Info kopieren", "Copy info", "Copier les infos", "Copiar información", "Copia informazioni", "Info kopiëren",
        "Copiar informações", "Kopiuj informacje", "Kopírovat informace", "Bilgileri kopyala"}},
    {"copied", {"Kopiert", "Copied", "Copié", "Copiado", "Copiato", "Gekopieerd", "Copiado", "Skopiowano", "Zkopírováno", "Kopyalandı"}},

    {"set.language", {"Sprache", "Language", "Langue", "Idioma", "Lingua", "Taal", "Idioma", "Język", "Jazyk", "Dil"}},
    {"set.language.auto", {"Automatisch (%1)", "Automatic (%1)", "Automatique (%1)", "Automático (%1)", "Automatica (%1)",
        "Automatisch (%1)", "Automático (%1)", "Automatycznie (%1)", "Automaticky (%1)", "Otomatik (%1)"}},
    {"set.log", {"Protokoll", "Log", "Journal", "Registro", "Registro eventi", "Logboek", "Registo", "Dziennik", "Protokol", "Günlük"}},
    {"set.log.level", {"Stufe", "Level", "Niveau", "Nivel", "Livello", "Niveau", "Nível", "Poziom", "Úroveň", "Düzey"}},
    {"log.off", {"Aus", "Off", "Désactivé", "Desactivado", "Disattivato", "Uit", "Desativado", "Wyłączony", "Vypnuto", "Kapalı"}},
    {"log.error", {"Nur Fehler", "Errors only", "Erreurs uniquement", "Solo errores", "Solo errori", "Alleen fouten", "Apenas erros",
        "Tylko błędy", "Jen chyby", "Yalnızca hatalar"}},
    {"log.warn", {"Fehler und Warnungen", "Errors and warnings", "Erreurs et avertissements", "Errores y advertencias", "Errori e avvisi",
        "Fouten en waarschuwingen", "Erros e avisos", "Błędy i ostrzeżenia", "Chyby a varování", "Hatalar ve uyarılar"}},
    {"log.info", {"Info", "Info", "Infos", "Información", "Info", "Info", "Informações", "Informacje", "Informace", "Bilgi"}},
    {"log.debug", {"Alles (Debug)", "Everything (debug)", "Tout (débogage)", "Todo (depuración)", "Tutto (debug)", "Alles (debug)",
        "Tudo (depuração)", "Wszystko (debug)", "Vše (ladění)", "Tümü (hata ayıklama)"}},
    {"set.log.max", {"Größe höchstens", "Maximum size", "Taille maximale", "Tamaño máximo", "Dimensione massima", "Maximale grootte",
        "Tamanho máximo", "Maks. rozmiar", "Max. velikost", "En büyük boyut"}},
    {"set.log.open", {"Protokollordner öffnen", "Open log folder", "Ouvrir le dossier du journal", "Abrir carpeta del registro",
        "Apri cartella del registro eventi", "Logboekmap openen", "Abrir pasta do registo", "Otwórz folder dziennika", "Otevřít složku protokolu",
        "Günlük klasörünü aç"}},
    {"set.trace", {"Diagnose aufzeichnen (bis zum Neustart von FileMaker)", "Record diagnostics (until FileMaker restarts)",
        "Enregistrer les diagnostics (jusqu'au redémarrage de FileMaker)", "Registrar diagnóstico (hasta reiniciar FileMaker)",
        "Registra diagnostica (fino al riavvio di FileMaker)", "Diagnose vastleggen (tot FileMaker opnieuw start)",
        "Registar diagnóstico (até reiniciar o FileMaker)", "Zapisuj diagnostykę (do ponownego uruchomienia FileMaker)",
        "Zaznamenávat diagnostiku (do restartu FileMakeru)", "Tanılama kaydet (FileMaker yeniden başlatılana kadar)"}},
    {"set.progress", {"Fortschrittsfenster", "Progress dialog", "Fenêtre de progression", "Cuadro de progreso", "Finestra di avanzamento",
        "Voortgangsvenster", "Janela de progresso", "Okno postępu", "Okno průběhu", "İlerleme penceresi"}},
    {"set.progress.delay", {"Erscheint nach", "Appears after", "Apparaît après", "Aparece tras", "Appare dopo", "Verschijnt na",
        "Aparece após", "Pojawia się po", "Zobrazí se po", "Gecikme"}},
    {"delay.0", {"sofort", "immediately", "immédiatement", "inmediatamente", "subito", "direct", "imediatamente", "natychmiast",
        "okamžitě", "hemen"}},
    {"decimal", {",", ".", ",", ",", ",", ",", ",", ",", ",", ","}},

    {"engines.bundle", {"Im Plugin enthalten", "Included in the plug-in", "Inclus dans le plug-in", "Incluidos en el plug-in",
        "Inclusi nel plug-in", "In de plug-in opgenomen", "Incluídos no plug-in", "Zawarte w plug-inie", "Součástí plug-inu", "Eklentiye dahil"}},
    {"engines.current", {"Aktuelle Version %1", "Current version %1", "Version actuelle %1", "Versión actual %1", "Versione attuale %1",
        "Huidige versie %1", "Versão atual %1", "Bieżąca wersja %1", "Aktuální verze %1", "Geçerli sürüm %1"}},
    {"engines.old", {"Alte Versionen: %1 (%2 MB)", "Old versions: %1 (%2 MB)", "Anciennes versions : %1 (%2 Mo)",
        "Versiones antiguas: %1 (%2 MB)", "Versioni precedenti: %1 (%2 MB)", "Oude versies: %1 (%2 MB)", "Versões antigas: %1 (%2 MB)",
        "Stare wersje: %1 (%2 MB)", "Staré verze: %1 (%2 MB)", "Eski sürümler: %1 (%2 MB)"}},
    {"engines.noold", {"Keine alten Versionen", "No old versions", "Aucune ancienne version", "Sin versiones antiguas",
        "Nessuna versione precedente", "Geen oude versies", "Sem versões antigas", "Brak starych wersji", "Žádné staré verze", "Eski sürüm yok"}},
    {"engines.delete", {"Alte Versionen löschen", "Delete old versions", "Supprimer les anciennes versions", "Eliminar versiones antiguas",
        "Elimina versioni precedenti", "Oude versies verwijderen", "Eliminar versões antigas", "Usuń stare wersje", "Smazat staré verze",
        "Eski sürümleri sil"}},
    {"engines.confirm", {"Alte Engine-Versionen löschen (%1)? gFM Core %2 nutzt sie nicht mehr.",
        "Delete old engine versions (%1)? gFM Core %2 no longer uses them.",
        "Supprimer les anciennes versions des moteurs (%1) ? gFM Core %2 ne les utilise plus.",
        "¿Eliminar las versiones antiguas de los motores (%1)? gFM Core %2 ya no las usa.",
        "Eliminare le versioni precedenti delle engine (%1)? gFM Core %2 non le usa più.",
        "Oude engineversies verwijderen (%1)? gFM Core %2 gebruikt ze niet meer.",
        "Eliminar as versões antigas dos motores (%1)? O gFM Core %2 já não as usa.",
        "Usunąć stare wersje silników (%1)? gFM Core %2 już ich nie używa.",
        "Smazat staré verze enginů (%1)? gFM Core %2 je už nepoužívá.",
        "Eski engine sürümleri silinsin mi (%1)? gFM Core %2 artık bunları kullanmıyor."}},

    {"set.allow", {"Freigegebene Programme (Process.*)", "Allowed programs (Process.*)", "Programmes autorisés (Process.*)",
        "Programas permitidos (Process.*)", "Programmi consentiti (Process.*)", "Toegestane programma's (Process.*)",
        "Programas permitidos (Process.*)", "Dozwolone programy (Process.*)", "Povolené programy (Process.*)",
        "İzin verilen programlar (Process.*)"}},
    {"allow.none", {"Keine Einträge", "No entries", "Aucune entrée", "Sin entradas", "Nessuna voce", "Geen items", "Sem entradas",
        "Brak wpisów", "Žádné položky", "Kayıt yok"}},
    {"allow.count", {"%1 Einträge", "%1 entries", "%1 entrées", "%1 entradas", "%1 voci", "%1 items", "%1 entradas", "Wpisy: %1",
        "Položky: %1", "%1 kayıt"}},
    {"allow.hint", {"Bearbeiten nur in process-allow.json", "Edit only in process-allow.json",
        "Modifiable uniquement dans process-allow.json", "Solo se edita en process-allow.json", "Modificabile solo in process-allow.json",
        "Alleen te bewerken in process-allow.json", "Edição apenas em process-allow.json", "Edycja tylko w process-allow.json",
        "Úpravy jen v souboru process-allow.json", "Yalnızca process-allow.json içinde düzenlenir"}},
    {"allow.open", {"Ordner öffnen", "Open folder", "Ouvrir le dossier", "Abrir carpeta", "Apri cartella", "Map openen", "Abrir pasta",
        "Otwórz folder", "Otevřít složku", "Klasörü aç"}},
    {"set.note", {"Gilt für diesen Benutzer auf diesem Rechner. Auf FileMaker Server: Core.SetSetting.",
        "Applies to this user on this computer. On FileMaker Server: Core.SetSetting.",
        "S'applique à cet utilisateur sur cet ordinateur. Sur FileMaker Server : Core.SetSetting.",
        "Se aplica a este usuario en este equipo. En FileMaker Server: Core.SetSetting.",
        "Vale per questo utente su questo computer. Su FileMaker Server: Core.SetSetting.",
        "Geldt voor deze gebruiker op deze computer. Op FileMaker Server: Core.SetSetting.",
        "Aplica-se a este utilizador neste computador. No FileMaker Server: Core.SetSetting.",
        "Dotyczy tego użytkownika na tym komputerze. Na FileMaker Server: Core.SetSetting.",
        "Platí pro tohoto uživatele na tomto počítači. Na FileMaker Serveru: Core.SetSetting.",
        "Bu bilgisayardaki bu kullanıcı için geçerlidir. FileMaker Server'da: Core.SetSetting."}},
};
// clang-format on

const char* kNames[kLangs] = {"Deutsch", "English", "Français", "Español", "Italiano", "Nederlands", "Português", "Polski", "Čeština", "Türkçe"};

int index_of(const std::string& lang) {
    const auto& l = settings::languages();
    for (int i = 0; i < kLangs && i < static_cast<int>(l.size()); ++i)
        if (l[static_cast<size_t>(i)] == lang) return i;
    return -1;
}

const Entry* find(const std::string& key) {
    for (const Entry& e : kTable)
        if (key == e.key) return &e;
    return nullptr;
}

}  // namespace

std::string text(const std::string& lang, const std::string& key) {
    const Entry* e = find(key);
    if (!e) return key;
    for (int i : {index_of(lang), 1, 0})
        if (i >= 0 && e->t[i] && *e->t[i]) return e->t[i];
    return key;
}

std::string text(const std::string& key) { return text(settings::ui_language(), key); }

std::string language_name(const std::string& code) {
    const int i = index_of(code);
    return i >= 0 ? kNames[i] : code;
}

std::string site_url(const std::string& lang, const std::string& path) {
    std::string u = "https://gofilemaker.de";
    if (settings::is_language(lang) && lang != "de") u += "/" + lang;
    return u + "/plugins/gfm-core/" + path;
}

std::vector<std::string> keys() {
    std::vector<std::string> out;
    for (const Entry& e : kTable) out.push_back(e.key);
    return out;
}

bool complete(const std::string& lang, const std::string& key) {
    const Entry* e = find(key);
    const int i = index_of(lang);
    return e && i >= 0 && e->t[i] && *e->t[i];
}

}  // namespace gfm::i18n
