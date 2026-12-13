// gFM Core – E-Rechnung: Katalog der Regeln und Modellschlüssel mit deutscher Erklärung, Vorlagen (siehe einvoice.h)
//
// Für FileMaker-Entwickler: jede Meldung von Check bekommt einen Hinweis, was zu tun ist, die Business-Term-Nummer
// der Norm und – wenn das Modell aus EInvoice.Map stammt – das FileMaker-Feld, aus dem der Wert kam.
#include <algorithm>
#include <cstring>

#include "biz/einvoice.h"
#include "biz/einvoice_model.h"
#include "xml/xsd.h"

namespace gfm::biz::einv {

namespace {

using namespace m;

struct RuleRow {
    const char* rule;
    const char* source;  // EN 16931, XRechnung, Peppol, Factur-X, gFM
    const char* title;
    const char* hint;
};

// Hinweise sprechen den Entwickler an: welcher Schlüssel im Modell, woher der Wert in der Regel kommt.
const RuleRow kRules[] = {
    // Kopf
    {"BR-02", "EN 16931", "Rechnungsnummer fehlt", "Schlüssel number füllen (BT-1), z. B. aus dem Feld Rechnungsnummer."},
    {"BR-03", "EN 16931", "Rechnungsdatum fehlt", "Schlüssel issueDate füllen (BT-2); FileMaker-Datum geht direkt, das Plugin wandelt es in JJJJ-MM-TT."},
    {"BR-05", "EN 16931", "Währung fehlt", "Schlüssel currency mit dem ISO-4217-Code füllen (EUR, CHF); ohne Angabe gilt EUR."},
    {"BR-16", "EN 16931", "Keine Position", "Mindestens eine Position in lines angeben (BG-25). Positionen z. B. per SQL aus der Positionstabelle holen (EInvoice.Map, lists.lines)."},
    {"BR-CL-01", "EN 16931", "Rechnungsart unbekannt", "typeCode nach UNTDID 1001: 380 Rechnung, 381 Gutschrift, 384 Korrektur, 326 Teilrechnung, 389 Gutschriftsverfahren."},
    {"XSD", "XML Schema", "XML entspricht nicht dem Schema",
     "Die XML passt nicht zum Schema ihrer Syntax (CII D16B, UBL 2.1 bzw. ebInterface 6.1): Element an falscher Stelle, "
     "Pflichtelement fehlt oder Wert im falschen Format. Empfangene Rechnung: beim Absender reklamieren. Mit gFM Core "
     "erzeugt: bitte melden – EInvoice.Create soll immer schemagültige XML liefern."},
    {"GFM-DATE", "gFM", "Datum nicht lesbar", "Datum als FileMaker-Datum, TT.MM.JJJJ oder JJJJ-MM-TT übergeben."},
    {"GFM-JSON", "gFM", "Falscher JSON-Aufbau", "Jede Position muss ein JSON-Objekt sein, z. B. mit JSONSetElement ( … ; \"lines[0].name\" ; … ; JSONString )."},
    // Beteiligte
    {"BR-06", "EN 16931", "Name des Verkäufers fehlt", "seller.name füllen (BT-27), meist aus den Firmenstammdaten."},
    {"BR-07", "EN 16931", "Name des Käufers fehlt", "buyer.name füllen (BT-44), z. B. Firma oder Vor- und Nachname des Kunden."},
    {"BR-08", "EN 16931", "Anschrift des Verkäufers fehlt", "seller.address mit street, postcode, city, country füllen (BG-5)."},
    {"BR-09", "EN 16931", "Land des Verkäufers fehlt", "seller.address.country: ISO-Code (DE, AT, CH) oder Ländername wie „Deutschland“ – das Plugin übersetzt."},
    {"BR-10", "EN 16931", "Anschrift des Käufers fehlt", "buyer.address mit street, postcode, city, country füllen (BG-8)."},
    {"BR-11", "EN 16931", "Land des Käufers fehlt", "buyer.address.country: ISO-Code oder Ländername. Leeres Land im Kundenstamm durch das eigene Land ersetzen."},
    {"BR-CO-9", "EN 16931", "USt-IdNr. ohne Ländercode", "Die USt-IdNr. beginnt immer mit dem Ländercode, z. B. DE123456789; die Steuernummer gehört nach taxNumber."},
    {"BR-62", "EN 16931", "Schema der elektronischen Adresse fehlt (Verkäufer)", "seller.electronicAddress als Text genügt („rechnung@firma.de“): das Plugin erkennt E-Mail (EM), Leitweg-ID (0204), USt-IdNr. (9930), GLN (0088)."},
    {"BR-63", "EN 16931", "Schema der elektronischen Adresse fehlt (Käufer)", "buyer.electronicAddress als Text genügt; das Schema wird aus der Form erkannt."},
    {"BR-DE-3", "XRechnung", "Ort des Verkäufers fehlt", "seller.address.city füllen."},
    {"BR-DE-4", "XRechnung", "PLZ des Verkäufers fehlt", "seller.address.postcode füllen."},
    {"BR-DE-8", "XRechnung", "Ort des Käufers fehlt", "buyer.address.city füllen."},
    {"BR-DE-9", "XRechnung", "PLZ des Käufers fehlt", "buyer.address.postcode füllen; bei Postfach die PLZ des Postfachs."},
    {"BR-DE-10", "XRechnung", "Lieferort fehlt", "delivery.address.city füllen – oder delivery.address ganz weglassen, wenn an die Rechnungsanschrift geliefert wird."},
    {"BR-DE-11", "XRechnung", "PLZ der Lieferanschrift fehlt", "delivery.address.postcode füllen – oder delivery.address weglassen."},
    {"BR-DE-2", "XRechnung", "Kontakt des Verkäufers fehlt", "seller.contact mit name, phone, email füllen (BG-6), z. B. aus dem Benutzer, der die Rechnung erstellt."},
    {"BR-DE-5", "XRechnung", "Kontaktname fehlt", "seller.contact.name füllen (Person oder Abteilung, z. B. „Buchhaltung“)."},
    {"BR-DE-6", "XRechnung", "Telefon des Kontakts fehlt", "seller.contact.phone füllen."},
    {"BR-DE-7", "XRechnung", "E-Mail des Kontakts fehlt", "seller.contact.email füllen."},
    {"BR-DE-27", "XRechnung", "Telefonnummer unplausibel", "Telefonnummer mit mindestens drei Ziffern angeben."},
    {"BR-DE-28", "XRechnung", "E-Mail-Adresse unplausibel", "E-Mail im Format name@domain.tld angeben, ohne Leerzeichen."},
    {"PEPPOL-EN16931-R020", "XRechnung/Peppol", "Elektronische Adresse des Verkäufers fehlt", "seller.electronicAddress angeben (BT-34). Bei XRechnung ergänzt das Plugin sie aus seller.contact.email, wenn vorhanden."},
    {"PEPPOL-EN16931-R010", "XRechnung/Peppol", "Elektronische Adresse des Käufers fehlt", "buyer.electronicAddress angeben (BT-49). Bei Behörden ist das meist die Leitweg-ID; das Plugin übernimmt sie aus buyerReference."},
    {"PEPPOL-EN16931-CL008", "Peppol", "Schema der elektronischen Adresse nicht erlaubt", "Peppol kennt keine E-Mail-Adressen: Peppol-ID des Empfängers angeben, z. B. 0088 GLN, 0204 Leitweg-ID, 9930 USt-IdNr."},
    {"PEPPOL-COMMON-R040", "Peppol", "GLN mit falscher Prüfziffer", "Die GLN (13 Ziffern, Schema 0088) im Stammsatz prüfen."},
    {"PEPPOL-EN16931-P0100", "Peppol", "Rechnungsart in Peppol nicht erlaubt", "Für Peppol BIS Billing z. B. 380 oder 381 verwenden; 389 nur mit Peppol Self-Billing."},
    {"PEPPOL-EN16931-R003", "Peppol", "Käuferreferenz oder Bestellnummer fehlt", "buyerReference oder orderReference füllen, z. B. die Bestellnummer des Kunden."},
    // Positionen
    {"BR-22", "EN 16931", "Menge fehlt", "lines[].quantity füllen; Zahlen mit Komma oder Punkt gehen beide."},
    {"BR-25", "EN 16931", "Artikelname fehlt", "lines[].name füllen (BT-153). Fehlt er, nimmt das Plugin die erste Zeile von description."},
    {"BR-26", "EN 16931", "Nettopreis fehlt", "lines[].price (Einzelpreis netto) füllen, oder grossPrice mit priceDiscount."},
    {"BR-27", "EN 16931", "Negativer Nettopreis", "Preise sind nie negativ: für Gutschriftspositionen die Menge negativ angeben oder typeCode 381 verwenden."},
    {"BR-28", "EN 16931", "Negativer Bruttopreis", "grossPrice positiv angeben; Rabatte gehören nach priceDiscount oder allowances."},
    {"GFM-PRICE", "gFM", "Preise passen nicht zusammen", "price muss grossPrice − priceDiscount sein; einen der drei Werte weglassen, dann rechnet das Plugin."},
    {"GFM-LINE", "gFM", "Positionsbetrag weicht ab", "lines[].net weglassen, dann rechnet das Plugin Menge × Preis − Nachlässe + Zuschläge, kaufmännisch gerundet."},
    {"GFM-UNIT", "gFM", "Einheit fehlt", "lines[].unit angeben – Klartext genügt (Stk., Std., Tag, kg, m, pauschal); sonst gilt H87 (Stück)."},
    {"GFM-UNIT-TEXT", "gFM", "Einheit unbekannt", "Einen Code nach UN/ECE Rec 20 angeben (H87 Stück, HUR Stunde, DAY Tag, KGM kg, MTR Meter, LS Pauschale, C62 Einheit) oder die Einheitentabelle der Lösung um eine Code-Spalte erweitern."},
    {"GFM-UNIT-ST", "gFM", "ST ist „Blatt“", "Wenn Stück gemeint ist: H87 angeben (oder „Stk.“, das Plugin übersetzt)."},
    {"BR-DE-14", "XRechnung", "Steuersatz fehlt", "lines[].taxRate füllen; für alle Positionen gleich: defaults.taxRate."},
    // Steuer
    {"BR-CO-4", "EN 16931", "Steuerkategorie fehlt", "lines[].taxCategory: S (Regelsatz), E (steuerbefreit), AE (Reverse Charge), K (innergemeinschaftlich), G (Ausfuhr), O (nicht steuerbar), Z (Nullsatz). Bei Satz > 0 setzt das Plugin S; Wörter wie „Reverse Charge“ werden übersetzt."},
    {"BR-S-05", "EN 16931", "Steuersatz fehlt", "lines[].taxRate (z. B. 19 oder 7) oder defaults.taxRate angeben."},
    {"BR-S-02", "EN 16931", "Steuer-ID des Verkäufers fehlt", "seller.vatId (USt-IdNr.) oder seller.taxNumber (Steuernummer) füllen."},
    {"BR-AE-02", "EN 16931", "Reverse Charge ohne USt-IdNr.", "Bei Kategorie AE brauchen Verkäufer und Käufer die USt-IdNr. (seller.vatId, buyer.vatId)."},
    {"BR-IC-02", "EN 16931", "Innergemeinschaftliche Lieferung ohne USt-IdNr.", "Bei Kategorie K brauchen Verkäufer und Käufer die USt-IdNr."},
    {"BR-IC-11", "EN 16931", "Lieferdatum fehlt (innergemeinschaftlich)", "delivery.date oder period.start/end angeben."},
    {"BR-IC-12", "EN 16931", "Lieferland fehlt (innergemeinschaftlich)", "delivery.address.country angeben (meist das Land des Käufers)."},
    {"BR-E-10", "EN 16931", "Befreiungsgrund fehlt", "taxes[].exemptionReason angeben; für Kleinunternehmer genügt \"smallBusiness\": true im Modell."},
    {"BR-O-11", "EN 16931", "Nicht steuerbar gemischt", "Eine Rechnung mit Kategorie O darf keine anderen Kategorien enthalten – getrennte Rechnungen erstellen."},
    {"BR-CO-18", "EN 16931", "Steueraufschlüsselung unvollständig", "taxes weglassen, dann rechnet das Plugin die Aufschlüsselung je Kategorie und Satz."},
    {"BR-S-08", "EN 16931", "Steuerbasis falsch", "taxes weglassen oder base an die Summe der Positionen anpassen; das Plugin rechnet sie selbst."},
    {"BR-S-09", "EN 16931", "Steuerbetrag falsch", "taxes weglassen, dann rechnet das Plugin Basis × Satz kaufmännisch gerundet."},
    // Nachlässe, Zuschläge
    {"BR-32", "EN 16931", "Steuerkategorie des Nachlasses fehlt", "allowances[].taxCategory und taxRate angeben (wie die Positionen, auf die sich der Nachlass bezieht)."},
    {"BR-37", "EN 16931", "Steuerkategorie des Zuschlags fehlt", "charges[].taxCategory und taxRate angeben."},
    {"BR-33", "EN 16931", "Grund des Nachlasses fehlt", "allowances[].reason (Text, z. B. „Treuerabatt“) oder reasonCode (UNTDID 5189, z. B. 95) angeben."},
    {"BR-38", "EN 16931", "Grund des Zuschlags fehlt", "charges[].reason (Text, z. B. „Versand“) oder reasonCode (UNTDID 7161, z. B. FC) angeben."},
    {"BR-41", "EN 16931", "Betrag des Nachlasses fehlt", "amount angeben oder percent (dann rechnet das Plugin mit der Basis)."},
    {"GFM-ALLOWANCE", "gFM", "Betrag passt nicht zu Prozent × Basis", "amount weglassen, dann rechnet das Plugin; oder percent weglassen."},
    // Summen
    {"BR-CO-10", "EN 16931", "Summe der Positionen falsch", "totals weglassen – das Plugin rechnet alle Summen."},
    {"BR-CO-11", "EN 16931", "Summe der Nachlässe falsch", "totals.allowances weglassen."},
    {"BR-CO-12", "EN 16931", "Summe der Zuschläge falsch", "totals.charges weglassen."},
    {"BR-CO-13", "EN 16931", "Nettobetrag falsch", "totals.net weglassen oder die Rundung in der Lösung prüfen (Positionen einzeln auf 2 Stellen runden)."},
    {"BR-CO-14", "EN 16931", "Steuerbetrag falsch", "totals.tax weglassen: die Norm rechnet die Steuer je Satz auf die Summe, nicht je Position."},
    {"BR-CO-15", "EN 16931", "Bruttobetrag falsch", "totals.gross weglassen."},
    {"BR-CO-16", "EN 16931", "Zahlbetrag falsch", "totals.payable weglassen; Anzahlungen nach totals.prepaid, Rundung nach totals.rounding."},
    {"BR-DEX-03", "XRechnung", "Betrag der Drittzahlung fehlt", "thirdPartyPayments[].amount angeben."},
    {"BR-DEX-09", "XRechnung", "Zahlbetrag mit Drittzahlungen falsch", "totals.payable weglassen."},
    {"GFM-FX-ROUNDING", "Factur-X", "Rundungsbetrag im Profil nicht möglich", "Profil zugferd-en16931 oder höher wählen, oder totals.rounding weglassen."},
    {"GFM-FX-TAXPOINT", "Factur-X", "Steuerdatum entfällt im Profil", "Nur zur Kenntnis; für das Steuerdatum Profil zugferd-en16931 wählen."},
    {"GFM-FX-SCHEME", "Factur-X", "Kennung ohne ISO-6523-Schema", "Schema als vierstelligen ISO-6523-Code angeben (z. B. 0088) oder die Kennung ohne Schema."},
    {"GFM-FX-EXTENDED", "Factur-X", "Angabe gibt es nur in EXTENDED", "priceVariants und effectivePrice schreibt nur das Profil zugferd-extended (ZUGFeRD 2.6); in anderen Formaten entfallen sie."},
    {"GFM-FX-PRICETYPE", "Factur-X", "Preisart ungültig", "priceVariants[].kind ist gross oder net, typeCode AAK (neuer Preis) oder AAL (alter Preis); je Art höchstens zwei, dazu kommt der maßgebliche Preis (BR-FXEXT-13/14)."},
    {"GFM-FX-INCLVAT", "Factur-X", "Preis inklusive USt wird nicht geschrieben", "priceInclVat/grossPriceInclVat liest das Plugin aus EXTENDED-Rechnungen, schreibt sie aber nicht: FeRD rät in Deutschland davon ab (BMF-Schreiben vom 15.10.2026)."},
    // Zahlung
    {"BR-CO-25", "EN 16931", "Fälligkeit fehlt", "dueDate oder paymentTerms (Text, z. B. „Zahlbar innerhalb 14 Tagen“) angeben."},
    {"BR-49", "EN 16931", "Zahlungsart fehlt", "payment.meansCode angeben (58 Überweisung, 59 Lastschrift) – bei IBAN setzt das Plugin 58, mit Mandat 59; Wörter wie „Überweisung“ gehen auch."},
    {"BR-61", "EN 16931", "Konto fehlt", "payment.accounts[0].iban angeben – oder kurz payment.iban."},
    {"BR-DE-1", "XRechnung", "Zahlungsangaben fehlen", "payment mit meansCode und Konto angeben; kurz: \"payment\": {\"iban\": …}."},
    {"BR-DE-23", "XRechnung", "Überweisung ohne IBAN", "payment.iban bzw. payment.accounts[0].iban angeben."},
    {"BR-DE-19", "XRechnung", "IBAN ungültig", "IBAN im Bankstamm prüfen (IBAN.Check); Leerzeichen entfernt das Plugin selbst."},
    {"BR-DE-29", "XRechnung", "Mandatsreferenz fehlt", "payment.directDebit.mandateId angeben."},
    {"BR-DE-30", "XRechnung", "Gläubiger-ID fehlt", "payment.directDebit.creditorId angeben (eigene Gläubiger-ID)."},
    {"BR-DE-31", "XRechnung", "Konto des Käufers fehlt", "payment.directDebit.debitedIban angeben (IBAN des Kunden aus dem Mandat)."},
    {"GFM-CID", "gFM", "Gläubiger-ID mit falscher Prüfziffer", "Gläubiger-ID prüfen (Payment.Validate ( \"creditorId\" ; … ))."},
    {"BR-DE-18", "XRechnung", "Skonto unvollständig", "payment.discountTerms[] mit days und percent angeben."},
    // Referenzen
    {"BR-DE-15", "XRechnung", "Käuferreferenz fehlt", "buyerReference füllen (BT-10): bei Behörden die Leitweg-ID aus dem Auftrag, sonst die Referenz des Kunden."},
    {"GFM-LEITWEG", "gFM", "Leitweg-ID unplausibel", "Leitweg-ID beim Auftraggeber erfragen; Aufbau Grobadresse-Feinadresse-Prüfziffer (Payment.Validate ( \"leitwegId\" ; … ))."},
    {"BR-DE-17", "XRechnung", "Rechnungsart in XRechnung nicht erlaubt", "Erlaubt: 326, 380, 381, 384, 389, 875, 876, 877."},
    {"BR-DE-26", "XRechnung", "Korrekturrechnung ohne Vorrechnung", "precedingInvoices[0].number (und date) der korrigierten Rechnung angeben."},
    {"GFM-CII-BG3", "gFM", "Mehrere Vorrechnungen", "CII nimmt nur eine vorherige Rechnung; für mehrere das UBL-Format wählen."},
    {"GFM-DEX", "gFM", "Drittzahlungen nur in der Extension", "Format xrechnung-ubl mit der specificationId der XRechnung-Extension wählen."},
    {"GFM-SUBLINES", "gFM", "Unterpositionen entfallen", "EInvoice.Create schreibt keine Unterpositionen (subLines); ihre Beträge stecken in der Hauptposition. Für eine Stückliste die Einzelteile in description oder attributes aufführen."},
    // Anhänge
    {"BR-DE-22", "XRechnung", "Dateiname doppelt", "Jeder Anhang braucht einen eigenen Dateinamen."},
    {"BR-52", "EN 16931", "Kennung des Anhangs fehlt", "attachments[].id angeben, z. B. die laufende Nummer oder den Dateinamen."},
    // Übersetzungen (Schwere info)
    {"GFM-NORM-UNIT", "gFM", "Einheit übersetzt", "Nur zur Kenntnis. Stimmt die Übersetzung nicht, den Code direkt angeben."},
    {"GFM-NORM-COUNTRY", "gFM", "Land übersetzt", "Nur zur Kenntnis."},
    {"GFM-NORM-CURRENCY", "gFM", "Währung übersetzt", "Nur zur Kenntnis."},
    {"GFM-NORM-NUMBER", "gFM", "Zahl gelesen", "Nur zur Kenntnis: Tausendertrenner und Währungszeichen wurden entfernt. Besser die Zahl ohne Formatierung übergeben (GetAsNumber)."},
    {"GFM-NORM-DATE", "gFM", "Datum in US-Schreibweise gelesen", "Prüfen, ob Monat und Tag stimmen; sicherer ist JJJJ-MM-TT oder TT.MM.JJJJ."},
    {"GFM-NORM-TAX", "gFM", "Steuerangabe übersetzt", "Nur zur Kenntnis."},
    {"GFM-NORM-TYPE", "gFM", "Rechnungsart übersetzt", "Nur zur Kenntnis. Gutschrift als Rechnungskorrektur ist 381, Gutschriftsverfahren (§ 14 Abs. 2 UStG) 389."},
    {"GFM-NORM-PAYMENT", "gFM", "Zahlungsart ergänzt", "Nur zur Kenntnis."},
    {"GFM-NORM-ADDRESS", "gFM", "Elektronische Adresse ergänzt", "Nur zur Kenntnis. Für Behörden ist die Leitweg-ID (0204) die richtige Adresse."},
    {"GFM-NORM-NAME", "gFM", "Artikelname aus Beschreibung", "Nur zur Kenntnis; für einen eigenen Kurznamen lines[].name füllen."},
};

struct KeyRow {
    const char* path;  // Positionen und Listen mit [], z. B. "lines[].unit"
    const char* bt;
    const char* label;
};

const KeyRow kKeys[] = {
    {"number", "BT-1", "Rechnungsnummer"},
    {"issueDate", "BT-2", "Rechnungsdatum"},
    {"typeCode", "BT-3", "Rechnungsart"},
    {"currency", "BT-5", "Währung"},
    {"taxCurrency", "BT-6", "Steuerwährung"},
    {"taxPointDate", "BT-7", "Steuerdatum"},
    {"taxPointDateCode", "BT-8", "Code des Steuerdatums"},
    {"dueDate", "BT-9", "Fälligkeitsdatum"},
    {"buyerReference", "BT-10", "Käuferreferenz (Leitweg-ID)"},
    {"projectReference", "BT-11", "Projektreferenz"},
    {"contractReference", "BT-12", "Vertragsnummer"},
    {"orderReference", "BT-13", "Bestellnummer des Käufers"},
    {"salesOrderReference", "BT-14", "Auftragsnummer des Verkäufers"},
    {"receivingAdviceReference", "BT-15", "Wareneingangsmeldung"},
    {"despatchAdviceReference", "BT-16", "Lieferschein"},
    {"tenderReference", "BT-17", "Ausschreibung/Los"},
    {"objectReference", "BT-18", "Objektkennung"},
    {"buyerAccountingReference", "BT-19", "Buchungsreferenz des Käufers"},
    {"paymentTerms", "BT-20", "Zahlungsbedingungen"},
    {"notes", "BG-1", "Bemerkungen"},
    {"notes[].subjectCode", "BT-21", "Betreff der Bemerkung"},
    {"notes[].text", "BT-22", "Bemerkung"},
    {"businessProcess", "BT-23", "Geschäftsprozess"},
    {"specificationId", "BT-24", "Spezifikation"},
    {"precedingInvoices", "BG-3", "Vorherige Rechnung"},
    {"precedingInvoices[].number", "BT-25", "Nummer der vorherigen Rechnung"},
    {"precedingInvoices[].date", "BT-26", "Datum der vorherigen Rechnung"},
    {"seller", "BG-4", "Verkäufer"},
    {"seller.name", "BT-27", "Name des Verkäufers"},
    {"seller.tradingName", "BT-28", "Handelsname des Verkäufers"},
    {"seller.ids", "BT-29", "Kennung des Verkäufers"},
    {"seller.legalId", "BT-30", "Registernummer des Verkäufers"},
    {"seller.vatId", "BT-31", "USt-IdNr. des Verkäufers"},
    {"seller.taxNumber", "BT-32", "Steuernummer des Verkäufers"},
    {"seller.legalInfo", "BT-33", "Rechtliche Angaben des Verkäufers"},
    {"seller.electronicAddress", "BT-34", "Elektronische Adresse des Verkäufers"},
    {"seller.address", "BG-5", "Anschrift des Verkäufers"},
    {"seller.address.street", "BT-35", "Straße des Verkäufers"},
    {"seller.address.line1", "BT-35", "Adresszeile 1 des Verkäufers"},
    {"seller.address.line2", "BT-36", "Adresszeile 2 des Verkäufers"},
    {"seller.address.line3", "BT-162", "Adresszeile 3 des Verkäufers"},
    {"seller.address.city", "BT-37", "Ort des Verkäufers"},
    {"seller.address.postcode", "BT-38", "PLZ des Verkäufers"},
    {"seller.address.subdivision", "BT-39", "Bundesland/Region des Verkäufers"},
    {"seller.address.country", "BT-40", "Land des Verkäufers"},
    {"seller.contact", "BG-6", "Kontakt des Verkäufers"},
    {"seller.contact.name", "BT-41", "Kontaktperson des Verkäufers"},
    {"seller.contact.phone", "BT-42", "Telefon des Verkäufers"},
    {"seller.contact.email", "BT-43", "E-Mail des Verkäufers"},
    {"buyer", "BG-7", "Käufer"},
    {"buyer.name", "BT-44", "Name des Käufers"},
    {"buyer.tradingName", "BT-45", "Handelsname des Käufers"},
    {"buyer.ids", "BT-46", "Kennung des Käufers (Kundennummer)"},
    {"buyer.legalId", "BT-47", "Registernummer des Käufers"},
    {"buyer.vatId", "BT-48", "USt-IdNr. des Käufers"},
    {"buyer.electronicAddress", "BT-49", "Elektronische Adresse des Käufers"},
    {"buyer.address", "BG-8", "Anschrift des Käufers"},
    {"buyer.address.street", "BT-50", "Straße des Käufers"},
    {"buyer.address.line1", "BT-50", "Adresszeile 1 des Käufers"},
    {"buyer.address.line2", "BT-51", "Adresszeile 2 des Käufers"},
    {"buyer.address.line3", "BT-163", "Adresszeile 3 des Käufers"},
    {"buyer.address.city", "BT-52", "Ort des Käufers"},
    {"buyer.address.postcode", "BT-53", "PLZ des Käufers"},
    {"buyer.address.subdivision", "BT-54", "Bundesland/Region des Käufers"},
    {"buyer.address.country", "BT-55", "Land des Käufers"},
    {"buyer.contact", "BG-9", "Kontakt des Käufers"},
    {"buyer.contact.name", "BT-56", "Kontaktperson des Käufers"},
    {"buyer.contact.phone", "BT-57", "Telefon des Käufers"},
    {"buyer.contact.email", "BT-58", "E-Mail des Käufers"},
    {"payee", "BG-10", "Zahlungsempfänger"},
    {"payee.name", "BT-59", "Name des Zahlungsempfängers"},
    {"payee.ids", "BT-60", "Kennung des Zahlungsempfängers"},
    {"payee.legalId", "BT-61", "Registernummer des Zahlungsempfängers"},
    {"taxRepresentative", "BG-11", "Steuervertreter"},
    {"taxRepresentative.name", "BT-62", "Name des Steuervertreters"},
    {"taxRepresentative.vatId", "BT-63", "USt-IdNr. des Steuervertreters"},
    {"taxRepresentative.address", "BG-12", "Anschrift des Steuervertreters"},
    {"taxRepresentative.address.country", "BT-69", "Land des Steuervertreters"},
    {"delivery", "BG-13", "Lieferung"},
    {"delivery.name", "BT-70", "Name des Warenempfängers"},
    {"delivery.locationId", "BT-71", "Kennung des Lieferorts"},
    {"delivery.date", "BT-72", "Lieferdatum"},
    {"period", "BG-14", "Leistungszeitraum"},
    {"period.start", "BT-73", "Beginn des Leistungszeitraums"},
    {"period.end", "BT-74", "Ende des Leistungszeitraums"},
    {"delivery.address", "BG-15", "Lieferanschrift"},
    {"delivery.address.street", "BT-75", "Straße der Lieferanschrift"},
    {"delivery.address.city", "BT-77", "Lieferort"},
    {"delivery.address.postcode", "BT-78", "PLZ der Lieferanschrift"},
    {"delivery.address.country", "BT-80", "Lieferland"},
    {"payment", "BG-16", "Zahlungsanweisungen"},
    {"payment.meansCode", "BT-81", "Zahlungsart"},
    {"payment.meansText", "BT-82", "Zahlungsart (Text)"},
    {"payment.remittanceInformation", "BT-83", "Verwendungszweck"},
    {"payment.accounts", "BG-17", "Überweisung"},
    {"payment.accounts[].iban", "BT-84", "IBAN"},
    {"payment.accounts[].name", "BT-85", "Kontoinhaber"},
    {"payment.accounts[].bic", "BT-86", "BIC"},
    {"payment.iban", "BT-84", "IBAN (Kurzform)"},
    {"payment.bic", "BT-86", "BIC (Kurzform)"},
    {"payment.accountName", "BT-85", "Kontoinhaber (Kurzform)"},
    {"payment.card", "BG-18", "Zahlungskarte"},
    {"payment.card.number", "BT-87", "Kartennummer (letzte Stellen)"},
    {"payment.card.holder", "BT-88", "Karteninhaber"},
    {"payment.directDebit", "BG-19", "Lastschrift"},
    {"payment.directDebit.mandateId", "BT-89", "Mandatsreferenz"},
    {"payment.directDebit.creditorId", "BT-90", "Gläubiger-ID"},
    {"payment.directDebit.debitedIban", "BT-91", "IBAN des Käufers"},
    {"payment.discountTerms", "BT-20", "Skonto"},
    {"payment.discountTerms[].days", "BT-20", "Skontotage"},
    {"payment.discountTerms[].percent", "BT-20", "Skontoprozent"},
    {"allowances", "BG-20", "Nachlässe auf Belegebene"},
    {"allowances[].amount", "BT-92", "Betrag des Nachlasses"},
    {"allowances[].baseAmount", "BT-93", "Basis des Nachlasses"},
    {"allowances[].percent", "BT-94", "Prozent des Nachlasses"},
    {"allowances[].taxCategory", "BT-95", "Steuerkategorie des Nachlasses"},
    {"allowances[].taxRate", "BT-96", "Steuersatz des Nachlasses"},
    {"allowances[].reason", "BT-97", "Grund des Nachlasses"},
    {"allowances[].reasonCode", "BT-98", "Code des Nachlassgrunds"},
    {"charges", "BG-21", "Zuschläge auf Belegebene"},
    {"charges[].amount", "BT-99", "Betrag des Zuschlags"},
    {"charges[].baseAmount", "BT-100", "Basis des Zuschlags"},
    {"charges[].percent", "BT-101", "Prozent des Zuschlags"},
    {"charges[].taxCategory", "BT-102", "Steuerkategorie des Zuschlags"},
    {"charges[].taxRate", "BT-103", "Steuersatz des Zuschlags"},
    {"charges[].reason", "BT-104", "Grund des Zuschlags"},
    {"charges[].reasonCode", "BT-105", "Code des Zuschlagsgrunds"},
    {"totals", "BG-22", "Summen"},
    {"totals.lineNet", "BT-106", "Summe der Positionen"},
    {"totals.allowances", "BT-107", "Summe der Nachlässe"},
    {"totals.charges", "BT-108", "Summe der Zuschläge"},
    {"totals.net", "BT-109", "Nettobetrag"},
    {"totals.tax", "BT-110", "Steuerbetrag"},
    {"totals.taxInTaxCurrency", "BT-111", "Steuerbetrag in Steuerwährung"},
    {"totals.gross", "BT-112", "Bruttobetrag"},
    {"totals.prepaid", "BT-113", "Anzahlung"},
    {"totals.rounding", "BT-114", "Rundungsbetrag"},
    {"totals.payable", "BT-115", "Zahlbetrag"},
    {"taxes", "BG-23", "Steueraufschlüsselung"},
    {"taxes[].base", "BT-116", "Steuerbasis"},
    {"taxes[].amount", "BT-117", "Steuerbetrag der Kategorie"},
    {"taxes[].category", "BT-118", "Steuerkategorie"},
    {"taxes[].rate", "BT-119", "Steuersatz"},
    {"taxes[].exemptionReason", "BT-120", "Befreiungsgrund"},
    {"taxes[].exemptionReasonCode", "BT-121", "Code des Befreiungsgrunds"},
    {"attachments", "BG-24", "Anhänge"},
    {"attachments[].id", "BT-122", "Kennung des Anhangs"},
    {"attachments[].description", "BT-123", "Beschreibung des Anhangs"},
    {"attachments[].uri", "BT-124", "Adresse des Anhangs"},
    {"attachments[].content", "BT-125", "Inhalt des Anhangs (Base64)"},
    {"attachments[].filename", "BT-125", "Dateiname des Anhangs"},
    {"attachments[].mimeType", "BT-125", "Dateityp des Anhangs"},
    {"lines", "BG-25", "Positionen"},
    {"lines[].id", "BT-126", "Positionsnummer"},
    {"lines[].note", "BT-127", "Bemerkung zur Position"},
    {"lines[].objectId", "BT-128", "Objektkennung der Position"},
    {"lines[].quantity", "BT-129", "Menge"},
    {"lines[].unit", "BT-130", "Einheit"},
    {"lines[].net", "BT-131", "Positionsbetrag netto"},
    {"lines[].orderLineReference", "BT-132", "Bestellposition"},
    {"lines[].accountingReference", "BT-133", "Buchungsreferenz der Position"},
    {"lines[].period.start", "BT-134", "Beginn des Positionszeitraums"},
    {"lines[].period.end", "BT-135", "Ende des Positionszeitraums"},
    {"lines[].allowances[].amount", "BT-136", "Nachlass auf die Position"},
    {"lines[].allowances[].baseAmount", "BT-137", "Basis des Positionsnachlasses"},
    {"lines[].allowances[].percent", "BT-138", "Prozent des Positionsnachlasses"},
    {"lines[].allowances[].reason", "BT-139", "Grund des Positionsnachlasses"},
    {"lines[].allowances[].reasonCode", "BT-140", "Code des Positionsnachlasses"},
    {"lines[].charges[].amount", "BT-141", "Zuschlag auf die Position"},
    {"lines[].charges[].baseAmount", "BT-142", "Basis des Positionszuschlags"},
    {"lines[].charges[].percent", "BT-143", "Prozent des Positionszuschlags"},
    {"lines[].charges[].reason", "BT-144", "Grund des Positionszuschlags"},
    {"lines[].charges[].reasonCode", "BT-145", "Code des Positionszuschlags"},
    {"lines[].price", "BT-146", "Nettopreis"},
    {"lines[].priceDiscount", "BT-147", "Preisnachlass"},
    {"lines[].grossPrice", "BT-148", "Bruttopreis"},
    {"lines[].priceBaseQuantity", "BT-149", "Preisbasismenge"},
    {"lines[].priceBaseUnit", "BT-150", "Einheit der Preisbasismenge"},
    {"lines[].priceVariants[]", "", "Factur-X EXTENDED (ZUGFeRD 2.6): weitere Preise mit Preisart – kind (gross/net), typeCode (AAK neuer, AAL alter Preis), amount, baseQuantity, baseUnit; höchstens zwei je Art"},
    {"lines[].effectivePrice", "", "Factur-X EXTENDED (ZUGFeRD 2.6): effektiver Nettopreis der Position"},
    {"lines[].priceInclVat", "", "Factur-X EXTENDED (ZUGFeRD 2.6): Nettopreis inklusive USt – nur beim Lesen"},
    {"lines[].grossPriceInclVat", "", "Factur-X EXTENDED (ZUGFeRD 2.6): Bruttopreis inklusive USt – nur beim Lesen"},
    {"lines[].taxCategory", "BT-151", "Steuerkategorie der Position"},
    {"lines[].taxRate", "BT-152", "Steuersatz der Position"},
    {"lines[].name", "BT-153", "Artikelname"},
    {"lines[].description", "BT-154", "Artikelbeschreibung"},
    {"lines[].sellerItemId", "BT-155", "Artikelnummer des Verkäufers"},
    {"lines[].buyerItemId", "BT-156", "Artikelnummer des Käufers"},
    {"lines[].standardId", "BT-157", "Standardkennung (z. B. GTIN)"},
    {"lines[].classifications", "BT-158", "Klassifizierung"},
    {"lines[].originCountry", "BT-159", "Ursprungsland"},
    {"lines[].attributes[].name", "BT-160", "Name des Artikelmerkmals"},
    {"lines[].attributes[].value", "BT-161", "Wert des Artikelmerkmals"},
    {"lines[].subLines", "BG-DEX-01", "Unterpositionen (XRechnung-Extension, Factur-X EXTENDED)"},
    {"lines[].lineStatusReasonCode", "", "Art der Position in Factur-X EXTENDED (DETAIL, GROUP, INFORMATION)"},
    {"thirdPartyPayments", "BG-DEX-09", "Zahlungen an Dritte"},
    {"smallBusiness", "", "Kleinunternehmer (gFM: setzt Kategorie E und den Befreiungsgrund)"},
    {"defaults", "", "Vorgaben für alle Positionen (gFM: unit, taxRate, taxCategory)"},
};

// "lines[3].allowances[0].amount" → "lines[].allowances[].amount"
std::string generic_path(const std::string& p) {
    std::string out;
    for (size_t i = 0; i < p.size(); ++i) {
        out += p[i];
        if (p[i] == '[') {
            const size_t e = p.find(']', i);
            if (e == std::string::npos) break;
            i = e - 1;
        }
    }
    return out;
}

const RuleRow* find_rule(const std::string& rule) {
    for (const RuleRow& r : kRules)
        if (rule == r.rule) return &r;
    // Peppol-Länderregeln für Deutschland: DE-R-002 ≙ BR-DE-2, DE-R-023-1 ≙ BR-DE-23
    if (rule.compare(0, 5, "DE-R-") == 0) {
        std::string n = rule.substr(5);
        n = n.substr(0, n.find('-'));
        while (n.size() > 1 && n[0] == '0') n.erase(0, 1);
        const std::string br = "BR-DE-" + n;
        for (const RuleRow& r : kRules)
            if (br == r.rule) return &r;
    }
    // BR-AE-08, BR-K-09 …: wie BR-S-08/-09
    if (rule.size() > 3 && rule.compare(0, 3, "BR-") == 0 && (rule.size() >= 3 && (rule.substr(rule.size() - 3) == "-08" || rule.substr(rule.size() - 3) == "-09"))) {
        const std::string generic = rule.substr(rule.size() - 3) == "-08" ? "BR-S-08" : "BR-S-09";
        for (const RuleRow& r : kRules)
            if (generic == r.rule) return &r;
    }
    return nullptr;
}

const KeyRow* find_key(const std::string& path) {
    std::string g = generic_path(path);
    while (!g.empty()) {
        for (const KeyRow& k : kKeys)
            if (g == k.path) return &k;
        // ohne Index am Ende ("lines[]" → "lines"), sonst eine Ebene höher
        if (g.size() > 2 && g.compare(g.size() - 2, 2, "[]") == 0) { g.resize(g.size() - 2); continue; }
        const size_t dot = g.rfind('.');
        if (dot == std::string::npos) break;
        g.resize(dot);
    }
    return nullptr;
}

// FileMaker-Feld aus dem Modell (_sources von EInvoice.Map): genauer Pfad, allgemeiner Pfad, dann höhere Ebenen
std::string source_of(const V* invoice, const std::string& path) {
    const V* src = jobj(invoice, "_sources");
    if (!src) return {};
    for (std::string p : {path, generic_path(path)}) {
        while (!p.empty()) {
            if (const V* v = src->get(p); v && v->is(T::String)) return v->s;
            if (p.size() > 2 && p.compare(p.size() - 2, 2, "[]") == 0) { p.resize(p.size() - 2); continue; }
            if (p.back() == ']') {
                const size_t b = p.rfind('[');
                if (b != std::string::npos) { p.resize(b); continue; }
            }
            const size_t dot = p.rfind('.');
            if (dot == std::string::npos) break;
            p.resize(dot);
        }
    }
    return {};
}

std::string rule_json(const RuleRow& r) {
    return json::object({{"rule", json::quote(r.rule)},
                         {"source", json::quote(r.source)},
                         {"title", json::quote(r.title)},
                         {"hint", json::quote(r.hint)}});
}
std::string key_json(const KeyRow& k) {
    std::vector<std::pair<std::string, std::string>> m = {{"path", json::quote(k.path)}};
    if (*k.bt) m.emplace_back("bt", json::quote(k.bt));
    m.emplace_back("label", json::quote(k.label));
    return json::object(m);
}

}  // namespace

std::string findings_json(const std::vector<Finding>& f, const json::Value* invoice) {
    std::vector<std::string> items;
    for (const Finding& x : f) {
        std::vector<std::pair<std::string, std::string>> m = {{"rule", json::quote(x.rule)},
                                                                {"severity", json::quote(x.severity)},
                                                                {"path", json::quote(x.path)},
                                                                {"message", json::quote(x.message)}};
        if (const RuleRow* r = find_rule(x.rule)) m.emplace_back("hint", json::quote(r->hint));
        if (const KeyRow* k = find_key(x.path)) {
            if (*k->bt) m.emplace_back("bt", json::quote(k->bt));
            m.emplace_back("label", json::quote(k->label));
        }
        const std::string field = source_of(invoice, x.path);
        if (!field.empty()) m.emplace_back("field", json::quote(field));
        items.push_back(json::object(m));
    }
    return json::array(items);
}

std::vector<Finding> schema_findings(const std::string& xml, const std::string& schema, std::string* schemaName, size_t maxFindings) {
    xml::SchemaSource src;
    src.builtin = schema.empty() ? "auto" : schema;
    const xml::ValidationResult r = xml::validate(xml, src, maxFindings);
    if (schemaName) *schemaName = r.schema;
    std::vector<Finding> out;
    for (const xml::SchemaIssue& is : r.errors) {
        std::string msg = is.element.empty() ? is.message : is.element + ": " + is.message;
        if (is.line > 0) msg += " (Zeile " + std::to_string(is.line) + ")";
        out.push_back({"XSD", "error", is.path, msg});
    }
    if (r.errorCount > r.errors.size())
        out.push_back({"XSD", "error", "", "… und " + std::to_string(r.errorCount - r.errors.size()) + " weitere Schemafehler"});
    for (const std::string& n : r.notes) out.push_back({"XSD", "info", "", n});  // ZUGFeRD 2.6 gegen D16B angeglichen
    return out;
}

std::string explain_json(const std::string& whatIn) {
    std::string what = whatIn;
    while (!what.empty() && (what.back() == ' ' || what.back() == '\r' || what.back() == '\n')) what.pop_back();
    if (what.empty()) {
        std::vector<std::string> rules, keys;
        for (const RuleRow& r : kRules) rules.push_back(rule_json(r));
        for (const KeyRow& k : kKeys) keys.push_back(key_json(k));
        return json::object({{"rules", json::array(rules)}, {"keys", json::array(keys)}});
    }
    std::string upper = what;
    for (char& c : upper)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
    if (const RuleRow* r = find_rule(upper)) {
        if (upper == r->rule) return rule_json(*r);
        RuleRow alias = *r;  // DE-R-…, BR-AE-08 …: unter dem gefragten Namen
        alias.rule = upper.c_str();
        if (upper.compare(0, 5, "DE-R-") == 0) alias.source = "Peppol (DE)";
        return rule_json(alias);
    }
    // BT-Nummer → Schlüssel
    if (upper.compare(0, 3, "BT-") == 0 || upper.compare(0, 3, "BG-") == 0) {
        std::vector<std::string> keys;
        for (const KeyRow& k : kKeys)
            if (upper == k.bt) keys.push_back(key_json(k));
        if (!keys.empty()) return json::array(keys);
    }
    if (const KeyRow* k = find_key(what)) return key_json(*k);
    throw Error(err::InvalidParameter, "Unbekannte Regel oder unbekannter Schlüssel: " + what,
                json::object({{"value", json::quote(what)}}));
}

// ---------------------------------------------------------------- Vorlagen
namespace {

const char* kTemplateBase = R"({
 "number": "RE-2026-0001", "typeCode": "380", "issueDate": "2026-12-10", "dueDate": "2026-12-24", "currency": "EUR",
 "seller": {"name": "Muster GmbH", "vatId": "DE123456789",
   "address": {"street": "Hauptstraße 1", "postcode": "10115", "city": "Berlin", "country": "DE"}},
 "buyer": {"name": "Beispiel AG",
   "address": {"street": "Ringstraße 2", "postcode": "20095", "city": "Hamburg", "country": "DE"}},
 "payment": {"meansCode": "58", "accounts": [{"iban": "DE89370400440532013000", "name": "Muster GmbH"}]},
 "paymentTerms": "Zahlbar innerhalb von 14 Tagen ohne Abzug",
 "lines": [{"id": "1", "name": "Beratung", "quantity": 3, "unit": "HUR", "price": 95.50, "taxCategory": "S", "taxRate": 19}]})";

const char* kTemplateOptional = R"({
 "orderReference": "B-4711", "salesOrderReference": "A-2026-0815", "projectReference": "P-100",
 "contractReference": "V-2026-01",
 "notes": [{"text": "Vielen Dank für Ihren Auftrag."}],
 "seller": {"tradingName": "Muster", "taxNumber": "12/345/67890", "legalId": {"id": "HRB 12345"},
   "electronicAddress": {"id": "rechnung@muster.example", "scheme": "EM"},
   "contact": {"name": "Erika Muster", "phone": "+49 30 123456", "email": "erika@muster.example"}},
 "buyer": {"vatId": "DE987654321", "ids": [{"id": "K-10001"}],
   "electronicAddress": {"id": "einkauf@beispiel.example", "scheme": "EM"},
   "contact": {"name": "Max Beispiel", "phone": "+49 40 654321", "email": "max@beispiel.example"}},
 "delivery": {"date": "2026-12-08", "address": {"street": "Lagerweg 5", "postcode": "20097", "city": "Hamburg", "country": "DE"}},
 "payment": {"remittanceInformation": "RE-2026-0001", "discountTerms": [{"days": 7, "percent": 2}]},
 "lines": [{"description": "Beratung vor Ort, drei Stunden", "sellerItemId": "ART-1",
            "standardId": {"id": "4000001000005", "scheme": "0160"}, "orderLineReference": "1", "priceBaseQuantity": 1}]})";

void merge(V& into, const V& extra) {
    if (into.is(T::Object) && extra.is(T::Object)) {
        for (const auto& [k, v] : extra.members) {
            V* cur = member(into, k);
            if (!cur) into.members.emplace_back(k, v);
            else merge(*cur, v);
        }
    } else if (into.is(T::Array) && extra.is(T::Array)) {
        for (size_t i = 0; i < extra.items.size() && i < into.items.size(); ++i) merge(into.items[i], extra.items[i]);
    }
}

// Codes bleiben stehen, alles andere wird leer
bool keeps_code(const std::string& key) {
    static const char* codes[] = {"typeCode", "currency", "meansCode", "unit", "taxCategory", "scheme", "country", "format"};
    for (const char* c : codes)
        if (key == c) return true;
    return false;
}
void blank(V& v, const std::string& key) {
    switch (v.type) {
    case T::Object:
        for (auto& [k, x] : v.members) blank(x, k);
        break;
    case T::Array:
        for (V& x : v.items) blank(x, key);
        break;
    case T::String:
    case T::Number:
    case T::Bool:
        if (!keeps_code(key)) v = str("");
        break;
    default: break;
    }
}

void help_for(const V& v, const std::string& path, std::vector<std::pair<std::string, std::string>>& out,
              std::vector<std::string>& seen) {
    if (v.is(T::Object)) {
        for (const auto& [k, x] : v.members) {
            if (!k.empty() && k[0] == '_') continue;
            help_for(x, path.empty() ? k : path + "." + k, out, seen);
        }
        return;
    }
    if (v.is(T::Array)) {
        for (const V& x : v.items) help_for(x, path + "[]", out, seen);
        if (!v.items.empty()) return;
    }
    if (std::find(seen.begin(), seen.end(), path) != seen.end()) return;
    seen.push_back(path);
    if (const KeyRow* k = find_key(path))
        out.emplace_back(path, json::quote(std::string(*k->bt ? std::string(k->bt) + " " : "") + k->label));
}

}  // namespace

json::Value template_model(const std::string& formatIn, const json::Value* options) {
    const std::string format = canonical_format(formatIn);
    V t = json::parse(kTemplateBase);
    const bool xr = format == "xrechnung-cii" || format == "xrechnung-ubl" || format == "zugferd-xrechnung";
    if (jflag(options, "optional", false)) merge(t, json::parse(kTemplateOptional));
    if (xr) {
        set_str(t, "buyerReference", "04011000-1234512345-06");
        merge(t, json::parse(R"({"seller": {"electronicAddress": {"id": "rechnung@muster.example", "scheme": "EM"},
            "contact": {"name": "Erika Muster", "phone": "+49 30 123456", "email": "erika@muster.example"}},
            "buyer": {"electronicAddress": {"id": "04011000-1234512345-06", "scheme": "0204"}}})"));
    } else if (format == "peppol") {
        set_str(t, "buyerReference", "B-4711");
        // Verkäufer und Käufer in Deutschland: Kontakt des Verkäufers ist Pflicht (DE-R-002)
        merge(t, json::parse(R"({"seller": {"contact": {"name": "Erika Muster", "phone": "+49 30 123456", "email": "erika@muster.example"}}})"));
        V* s = member(t, "seller");
        V* b = member(t, "buyer");
        V ea = obj();
        set_str(ea, "id", "4000001000005");
        set_str(ea, "scheme", "0088");
        set(*s, "electronicAddress", ea);
        set_str(ea, "id", "4000002000004");
        set(*b, "electronicAddress", ea);
    } else if (format == "ebinterface") {
        set_str(t, "orderReference", "B-4711");
    }
    if (!format.empty()) set_str(t, "format", format);
    if (jstr(options, "values") == "empty") blank(t, "");
    if (jflag(options, "help", false)) {
        std::vector<std::pair<std::string, std::string>> h;
        std::vector<std::string> seen;
        help_for(t, "", h, seen);
        t.members.emplace_back("_help", json::parse(json::object(h)));
    }
    return t;
}

}  // namespace gfm::biz::einv
