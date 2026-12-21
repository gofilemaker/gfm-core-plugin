// gFM Core – Modul Kalender und Kontakte (macOS: EventKit, Contacts.framework), Block 9
//
// Ersetzt MBS Events.* (Apple-Kalenderabgleich in gFM-Business, Ordner Layoutscripte/Kalender/
// Apple Sync) und MBS Addressbook.* (ts.prf_Import_Adressbuch_Mac_OS_X). Statt Objekt-Handles
// arbeitet gFM Core mit JSON: ein Termin bzw. Kontakt ist ein JSON-Objekt, Listen sind Arrays.
//
// Zugriff: macOS fragt einmal im Namen von FileMaker Pro (Systemeinstellungen › Datenschutz &
// Sicherheit › Kalender bzw. Kontakte). FileMaker Pro 26 hat NSCalendarsUsageDescription und
// NSContactsUsageDescription; laut Apple TN3153 dient NSCalendarsUsageDescription unter macOS 14+
// als Ersatz für den neuen Schlüssel für Vollzugriff. Calendar.Access ( 1 ) bzw. Contacts.Access ( 1 )
// stößt die Abfrage an und kehrt sofort zurück ("wait"), wie MBS Events.requestAccessToEntityType.
//
// Datum/Zeit: Eingabe als FileMaker-Datum/-Zeitstempel oder Text (ISO 8601, 09.12.2026 10:30);
// Ausgabe als Ortszeit "YYYY-MM-DD HH:MM:SS", ganztägige Termine als "YYYY-MM-DD".
// Kontaktnotizen bleiben außen vor: Apple gibt sie nur mit einer eigenen Berechtigung heraus.
#import <AppKit/AppKit.h>
#import <Contacts/Contacts.h>
#import <EventKit/EventKit.h>
#import <Foundation/Foundation.h>

#include "core/fmx.h"
#include "FMWrapper/FMXDateTime.h"

#include <atomic>
#include <cmath>

namespace gfm {
namespace {

using json::Value;
using Members = std::vector<std::pair<std::string, std::string>>;

// ================================================================== Hilfen
NSString* ns(const std::string& utf8) {
    NSString* s = [[NSString alloc] initWithBytes:utf8.data() length:utf8.size() encoding:NSUTF8StringEncoding];
    return s ? s : [NSString string];  // kein @"": EventKit/Contacts behalten Werte über das Entladen hinaus
}

std::string utf8(NSString* s) {
    const char* c = s.UTF8String;
    return c ? std::string(c) : std::string();
}

std::string q(NSString* s) { return json::quote(utf8(s)); }

// FileMaker trennt Zeilen mit CR; Kalender und Kontakte erwarten LF.
NSString* text_in(const std::string& t) {
    std::string r;
    r.reserve(t.size());
    for (size_t i = 0; i < t.size(); ++i) {
        if (t[i] == '\r') {
            if (i + 1 < t.size() && t[i + 1] == '\n') ++i;
            r += '\n';
        } else {
            r += t[i];
        }
    }
    return ns(r);
}

const Value* member(const Value& v, const char* key) {
    const Value* x = v.get(key);
    return x && !x->is(Value::Type::Null) ? x : nullptr;
}

bool flag(const Value& x) {
    if (x.is(Value::Type::Bool)) return x.b;
    if (x.is(Value::Type::Number)) return x.n != 0;
    const std::string t = utf::to_lower_ascii(x.text());
    return t == "1" || t == "true" || t == "ja" || t == "yes" || t == "wahr";
}

Value parse_json_object(const std::string& text, const char* name) {
    if (text.empty()) {
        Value v;
        v.type = Value::Type::Object;
        return v;
    }
    Value v = json::parse(text);
    if (!v.is(Value::Type::Object)) throw Error(err::InvalidParameter, std::string(name) + " muss ein JSON-Objekt sein");
    return v;
}

// ================================================================== Datum/Zeit
NSCalendar* gregorian() {
    NSCalendar* c = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    c.timeZone = [NSTimeZone localTimeZone];
    return c;
}

std::string date_text(NSDate* d, bool dateOnly) {
    if (!d) return {};
    const NSCalendarUnit units = NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay | NSCalendarUnitHour |
                                 NSCalendarUnitMinute | NSCalendarUnitSecond;
    NSDateComponents* c = [gregorian() components:units fromDate:d];
    datetime::Parts p;
    p.year = static_cast<int>(c.year), p.month = static_cast<int>(c.month), p.day = static_cast<int>(c.day);
    p.hasTime = !dateOnly;
    p.hour = static_cast<int>(c.hour), p.minute = static_cast<int>(c.minute), p.second = static_cast<int>(c.second);
    return datetime::format(p);
}

std::string qdate(NSDate* d, bool dateOnly = false) { return json::quote(date_text(d, dateOnly)); }

NSDate* make_date(const datetime::Parts& p) {
    NSDateComponents* c = [[NSDateComponents alloc] init];
    c.year = p.year, c.month = p.month, c.day = p.day;
    c.hour = p.hasTime ? p.hour : 0, c.minute = p.hasTime ? p.minute : 0, c.second = p.hasTime ? p.second : 0;
    NSCalendar* cal = gregorian();
    if (p.hasOffset) cal.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:p.offsetMinutes * 60];
    return [cal dateFromComponents:c];
}

NSDate* date_from_text(const std::string& t, const std::string& name, bool* hasTime) {
    datetime::Parts p;
    if (!datetime::parse(t, p))
        throw Error(err::InvalidParameter, name + ": Datum/Zeit nicht lesbar (z. B. 2026-12-09 10:30 oder 09.12.2026)",
                    json::object({{"wert", json::quote(t)}}));
    if (hasTime) *hasTime = p.hasTime;
    return make_date(p);
}

// FileMaker-Datum/-Zeitstempel direkt, sonst Text.
NSDate* date_arg(Context& ctx, fmx::uint32 i, const char* name, bool* hasTime) {
    const fmx::Data& d = ctx.args.data(i);
    const auto t = d.GetNativeType();
    if (t == fmx::Data::kDTDate || t == fmx::Data::kDTTimeStamp) {
        const fmx::DateTime& dt = t == fmx::Data::kDTDate ? d.GetAsDate() : d.GetAsTimeStamp();
        datetime::Parts p;
        p.year = dt.GetYear(), p.month = dt.GetMonth(), p.day = dt.GetDay();
        p.hasTime = t == fmx::Data::kDTTimeStamp;
        if (p.hasTime) p.hour = static_cast<int>(dt.GetHour()), p.minute = dt.GetMinute(), p.second = dt.GetSec();
        if (hasTime) *hasTime = p.hasTime;
        return make_date(p);
    }
    return date_from_text(ctx.args.required(i, name), name, hasTime);
}

NSDate* add_days(NSDate* d, NSInteger days) { return [gregorian() dateByAddingUnit:NSCalendarUnitDay value:days toDate:d options:0]; }

// ================================================================== Zugriff
std::atomic<bool> g_calRequestPending{false};
std::atomic<bool> g_conRequestPending{false};

EKEventStore* event_store() {
    static EKEventStore* s = [[EKEventStore alloc] init];
    return s;
}

CNContactStore* contact_store() {
    static CNContactStore* s = [[CNContactStore alloc] init];
    return s;
}

// Rohwerte statt der (teils veralteten) Konstanten: 3 = Vollzugriff (früher "authorized"), 4 = nur Schreiben.
std::string calendar_status() {
    switch (static_cast<long>([EKEventStore authorizationStatusForEntityType:EKEntityTypeEvent])) {
        case 0: return "notDetermined";
        case 1: return "restricted";
        case 2: return "denied";
        case 3: return "fullAccess";
        case 4: return "writeOnly";
        default: return "unknown";
    }
}

std::string contacts_status() {
    switch (static_cast<long>([CNContactStore authorizationStatusForEntityType:CNEntityTypeContacts])) {
        case 0: return "notDetermined";
        case 1: return "restricted";
        case 2: return "denied";
        case 3: return "fullAccess";
        case 4: return "limited";
        default: return "unknown";
    }
}

void require_calendar(bool writeOnlyEnough) {
    const std::string st = calendar_status();
    if (st == "fullAccess" || (writeOnlyEnough && st == "writeOnly")) return;
    throw Error(err::PimAccessDenied, "Kein Zugriff auf die Kalender (" + st + ")",
                json::object({{"status", json::quote(st)},
                              {"hint", json::quote("GFM ( \"Calendar.Access\" ; 1 ) aufrufen bzw. Systemeinstellungen › Datenschutz & "
                                                   "Sicherheit › Kalender › FileMaker Pro: Vollzugriff")}}));
}

void require_contacts() {
    const std::string st = contacts_status();
    if (st == "fullAccess" || st == "limited") return;
    throw Error(err::PimAccessDenied, "Kein Zugriff auf die Kontakte (" + st + ")",
                json::object({{"status", json::quote(st)},
                              {"hint", json::quote("GFM ( \"Contacts.Access\" ; 1 ) aufrufen bzw. Systemeinstellungen › Datenschutz & "
                                                   "Sicherheit › Kontakte › FileMaker Pro")}}));
}

// GFM ( "Calendar.Access" { ; anfordern } ) → fullAccess | writeOnly | denied | restricted | notDetermined | wait
void calendar_access(Context& ctx) {
    const bool ask = ctx.args.integer(0, 0) != 0;
    std::string st = calendar_status();
    if (ask && st == "notDetermined" && !g_calRequestPending.exchange(true)) {
        auto done = ^(BOOL, NSError*) {
          [event_store() reset];
          g_calRequestPending = false;
        };
        if (@available(macOS 14.0, *))
            [event_store() requestFullAccessToEventsWithCompletion:done];
        else
            [event_store() requestAccessToEntityType:EKEntityTypeEvent completion:done];
    }
    if (st == "notDetermined" && g_calRequestPending) st = "wait";
    set_text(ctx.result, st);
}

void contacts_access(Context& ctx) {
    const bool ask = ctx.args.integer(0, 0) != 0;
    std::string st = contacts_status();
    if (ask && st == "notDetermined" && !g_conRequestPending.exchange(true)) {
        [contact_store() requestAccessForEntityType:CNEntityTypeContacts
                                  completionHandler:^(BOOL, NSError*) {
                                    g_conRequestPending = false;
                                  }];
    }
    if (st == "notDetermined" && g_conRequestPending) st = "wait";
    set_text(ctx.result, st);
}

// ================================================================== Kalender
std::string color_hex(NSColor* c) {
    NSColor* s = c ? [c colorUsingColorSpace:[NSColorSpace sRGBColorSpace]] : nil;
    if (!s) return {};
    char buf[8];
    std::snprintf(buf, sizeof buf, "#%02X%02X%02X", static_cast<int>(std::lround(s.redComponent * 255)),
                  static_cast<int>(std::lround(s.greenComponent * 255)), static_cast<int>(std::lround(s.blueComponent * 255)));
    return buf;
}

NSColor* color_in(const std::string& hex) {
    unsigned r = 0, g = 0, b = 0;
    if (hex.size() != 7 || hex[0] != '#' || std::sscanf(hex.c_str() + 1, "%2x%2x%2x", &r, &g, &b) != 3)
        throw Error(err::InvalidParameter, "Farbe als #RRGGBB angeben", json::object({{"wert", json::quote(hex)}}));
    return [NSColor colorWithSRGBRed:r / 255.0 green:g / 255.0 blue:b / 255.0 alpha:1];
}

const char* calendar_type(EKCalendarType t) {
    switch (t) {
        case EKCalendarTypeLocal: return "local";
        case EKCalendarTypeCalDAV: return "calDAV";
        case EKCalendarTypeExchange: return "exchange";
        case EKCalendarTypeSubscription: return "subscription";
        case EKCalendarTypeBirthday: return "birthday";
    }
    return "unknown";
}

const char* source_type(EKSourceType t) {
    switch (t) {
        case EKSourceTypeLocal: return "local";
        case EKSourceTypeExchange: return "exchange";
        case EKSourceTypeCalDAV: return "calDAV";
        case EKSourceTypeMobileMe: return "mobileMe";
        case EKSourceTypeSubscribed: return "subscribed";
        case EKSourceTypeBirthdays: return "birthdays";
    }
    return "unknown";
}

std::string calendar_json(EKCalendar* c, EKCalendar* def) {
    return json::object({{"id", q(c.calendarIdentifier)},
                         {"title", q(c.title)},
                         {"type", json::quote(calendar_type(c.type))},
                         {"source", json::object({{"id", q(c.source.sourceIdentifier)},
                                                  {"title", q(c.source.title)},
                                                  {"type", json::quote(source_type(c.source.sourceType))}})},
                         {"color", json::quote(color_hex(c.color))},
                         {"allowsModify", json::boolean(c.allowsContentModifications)},
                         {"subscribed", json::boolean(c.isSubscribed)},
                         {"default", json::boolean(def && [c.calendarIdentifier isEqualToString:def.calendarIdentifier])}});
}

const char* event_status(EKEventStatus s) {
    switch (s) {
        case EKEventStatusConfirmed: return "confirmed";
        case EKEventStatusTentative: return "tentative";
        case EKEventStatusCanceled: return "canceled";
        default: return "none";
    }
}

std::string event_json(EKEvent* e) {
    const bool allDay = e.allDay;
    // Ganztägig: Ende ist der letzte Tag (EventKit speichert das Ende teils als Mitternacht des Folgetags)
    NSDate* end = allDay && e.endDate ? [e.endDate dateByAddingTimeInterval:-1] : e.endDate;
    std::vector<std::string> alarms;
    for (EKAlarm* a in e.alarms)
        if (!a.absoluteDate) alarms.push_back(json::number(static_cast<long long>(std::lround(-a.relativeOffset / 60.0))));
    return json::object({{"id", q(e.calendarItemIdentifier)},
                         {"eventId", q(e.eventIdentifier)},
                         {"externalId", q(e.calendarItemExternalIdentifier)},
                         {"calendarId", q(e.calendar.calendarIdentifier)},
                         {"calendar", q(e.calendar.title)},
                         {"title", q(e.title)},
                         {"location", q(e.location)},
                         {"notes", q(e.notes)},
                         {"url", q(e.URL.absoluteString)},
                         {"allDay", json::boolean(allDay)},
                         {"start", qdate(e.startDate, allDay)},
                         {"end", qdate(end, allDay)},
                         {"timeZone", q(e.timeZone.name)},
                         {"created", qdate(e.creationDate)},
                         {"lastModified", qdate(e.lastModifiedDate)},
                         {"status", json::quote(event_status(e.status))},
                         {"recurring", json::boolean(e.hasRecurrenceRules)},
                         {"occurrence", qdate(e.occurrenceDate, allDay)},
                         {"alarms", json::array(alarms)}});
}

EKCalendar* find_calendar(const std::string& key) {
    NSString* k = ns(key);
    EKCalendar* c = [event_store() calendarWithIdentifier:k];
    if (c) return c;
    for (EKCalendar* x in [event_store() calendarsForEntityType:EKEntityTypeEvent])
        if ([x.title isEqualToString:k]) return x;
    throw Error(err::PimNotFound, "Kalender nicht gefunden", json::object({{"kalender", json::quote(key)}}));
}

EKEvent* find_event(const std::string& id) {
    NSString* k = ns(id);
    EKCalendarItem* item = [event_store() calendarItemWithIdentifier:k];
    if ([item isKindOfClass:[EKEvent class]]) return (EKEvent*)item;
    EKEvent* e = [event_store() eventWithIdentifier:k];
    if (e) return e;
    throw Error(err::PimNotFound, "Termin nicht gefunden", json::object({{"id", json::quote(id)}}));
}

void calendar_calendars(Context& ctx) {
    require_calendar(false);
    EKCalendar* def = event_store().defaultCalendarForNewEvents;
    std::vector<std::string> items;
    for (EKCalendar* c in [event_store() calendarsForEntityType:EKEntityTypeEvent]) items.push_back(calendar_json(c, def));
    set_text(ctx.result, json::array(items));
}

void calendar_sources(Context& ctx) {
    require_calendar(false);
    std::vector<std::string> items;
    for (EKSource* s in event_store().sources)
        items.push_back(json::object(
            {{"id", q(s.sourceIdentifier)}, {"title", q(s.title)}, {"type", json::quote(source_type(s.sourceType))}}));
    set_text(ctx.result, json::array(items));
}

// GFM ( "Calendar.Events" ; von ; bis { ; kalender } ) – kalender: ID, Titel oder JSON-Array davon
void calendar_events(Context& ctx) {
    require_calendar(false);
    bool fromTime = false, toTime = false;
    NSDate* from = date_arg(ctx, 0, "von", &fromTime);
    NSDate* to = date_arg(ctx, 1, "bis", &toTime);
    if (!toTime) to = add_days(to, 1);  // Datum ohne Zeit: der ganze Tag gehört dazu
    if ([to compare:from] != NSOrderedDescending) throw Error(err::InvalidParameter, "bis muss nach von liegen");
    if ([to timeIntervalSinceDate:from] > 4 * 366 * 86400.0)
        throw Error(err::InvalidParameter, "Zeitraum höchstens 4 Jahre (Grenze von EventKit)");
    NSMutableArray<EKCalendar*>* cals = nil;
    const std::string sel = ctx.args.text(2);
    if (!sel.empty()) {
        cals = [NSMutableArray array];
        if (sel.front() == '[') {
            for (const Value& x : json::parse(sel).items) [cals addObject:find_calendar(x.text())];
        } else {
            [cals addObject:find_calendar(sel)];
        }
    }
    NSPredicate* p = [event_store() predicateForEventsWithStartDate:from endDate:to calendars:cals];
    NSArray<EKEvent*>* evs = [[event_store() eventsMatchingPredicate:p] sortedArrayUsingSelector:@selector(compareStartDateWithEvent:)];
    std::vector<std::string> items;
    for (EKEvent* e in evs) items.push_back(event_json(e));
    set_text(ctx.result, json::array(items));
}

void calendar_event(Context& ctx) {
    require_calendar(false);
    set_text(ctx.result, event_json(find_event(ctx.args.required(0, "id"))));
}

void calendar_find_external(Context& ctx) {
    require_calendar(false);
    std::vector<std::string> items;
    for (EKCalendarItem* i in [event_store() calendarItemsWithExternalIdentifier:ns(ctx.args.required(0, "externeId"))])
        if ([i isKindOfClass:[EKEvent class]]) items.push_back(event_json((EKEvent*)i));
    set_text(ctx.result, json::array(items));
}

EKSpan span_of(const Value& opts) {
    const Value* s = member(opts, "span");
    return s && utf::to_lower_ascii(s->text()) == "future" ? EKSpanFutureEvents : EKSpanThisEvent;
}

// GFM ( "Calendar.Save" ; termin { ; optionen } ) – ohne id neu, mit id ändern (nur angegebene Felder)
void calendar_save(Context& ctx) {
    require_calendar(true);
    const Value t = parse_json_object(ctx.args.required(0, "termin"), "termin");
    const Value opts = parse_json_object(ctx.args.text(1), "optionen");
    const Value* id = member(t, "id");
    const bool isNew = !id || id->text().empty();
    EKEvent* e = isNew ? [EKEvent eventWithEventStore:event_store()] : find_event(id->text());
    if (const Value* c = member(t, "calendarId") ? member(t, "calendarId") : member(t, "calendar"))
        e.calendar = find_calendar(c->text());
    else if (isNew)
        e.calendar = event_store().defaultCalendarForNewEvents;
    if (!e.calendar) throw Error(err::PimSaveFailed, "Kein Kalender für den Termin (kein Standardkalender eingerichtet)");
    if (const Value* x = member(t, "title")) e.title = text_in(x->text());
    if (const Value* x = member(t, "location")) e.location = text_in(x->text());
    if (const Value* x = member(t, "notes")) e.notes = text_in(x->text());
    if (const Value* x = member(t, "url")) e.URL = x->text().empty() ? nil : [NSURL URLWithString:ns(x->text())];
    if (const Value* x = member(t, "timeZone"))
        e.timeZone = x->text().empty() ? nil : [NSTimeZone timeZoneWithName:ns(x->text())];
    bool allDay = e.allDay;
    if (const Value* x = member(t, "allDay")) allDay = flag(*x);
    bool startTime = true, endTime = true;
    NSDate* start = nil;
    NSDate* end = nil;
    if (const Value* x = member(t, "start")) start = date_from_text(x->text(), "start", &startTime);
    if (const Value* x = member(t, "end")) end = date_from_text(x->text(), "end", &endTime);
    if (isNew && !start) throw Error(err::MissingParameter, "termin.start fehlt");
    if (start && !startTime && !member(t, "allDay")) allDay = true;  // nur Datum → ganztägig
    e.allDay = allDay;
    if (start) e.startDate = start;
    if (end) {
        e.endDate = end;
    } else if (start) {
        e.endDate = allDay ? start : [start dateByAddingTimeInterval:3600];
    }
    if ([e.endDate compare:e.startDate] == NSOrderedAscending) throw Error(err::InvalidParameter, "end liegt vor start");
    if (const Value* a = member(t, "alarms")) {
        NSMutableArray<EKAlarm*>* list = [NSMutableArray array];
        for (const Value& m : a->items) [list addObject:[EKAlarm alarmWithRelativeOffset:-60.0 * static_cast<double>(m.integer(0))]];
        e.alarms = list;
    }
    NSError* err = nil;
    if (![event_store() saveEvent:e span:span_of(opts) commit:YES error:&err])
        throw Error(err::PimSaveFailed, "Termin nicht gespeichert: " + utf8(err.localizedDescription));
    set_text(ctx.result, event_json(e));
}

void calendar_delete(Context& ctx) {
    require_calendar(false);
    EKEvent* e = find_event(ctx.args.required(0, "id"));
    const Value opts = parse_json_object(ctx.args.text(1), "optionen");
    NSError* err = nil;
    if (![event_store() removeEvent:e span:span_of(opts) commit:YES error:&err])
        throw Error(err::PimSaveFailed, "Termin nicht gelöscht: " + utf8(err.localizedDescription));
    set_text(ctx.result, "");
}

// GFM ( "Calendar.CreateCalendar" ; name { ; optionen } ) – optionen: source (ID/Titel), color (#RRGGBB)
void calendar_create(Context& ctx) {
    require_calendar(false);
    const std::string name = ctx.args.required(0, "name");
    const Value opts = parse_json_object(ctx.args.text(1), "optionen");
    EKSource* source = nil;
    if (const Value* s = member(opts, "source")) {
        for (EKSource* x in event_store().sources)
            if ([x.sourceIdentifier isEqualToString:ns(s->text())] || [x.title isEqualToString:ns(s->text())]) source = x;
        if (!source) throw Error(err::PimNotFound, "Kalenderquelle nicht gefunden", json::object({{"source", json::quote(s->text())}}));
    } else {
        for (EKSource* x in event_store().sources)
            if (x.sourceType == EKSourceTypeLocal) source = x;  // „Auf meinem Mac“, falls vorhanden
        if (!source) source = event_store().defaultCalendarForNewEvents.source;
    }
    if (!source) throw Error(err::PimSaveFailed, "Keine Kalenderquelle vorhanden");
    EKCalendar* c = [EKCalendar calendarForEntityType:EKEntityTypeEvent eventStore:event_store()];
    c.title = ns(name);
    c.source = source;
    if (const Value* x = member(opts, "color")) c.color = color_in(x->text());
    NSError* err = nil;
    if (![event_store() saveCalendar:c commit:YES error:&err])
        throw Error(err::PimSaveFailed, "Kalender nicht angelegt: " + utf8(err.localizedDescription));
    set_text(ctx.result, calendar_json(c, event_store().defaultCalendarForNewEvents));
}

void calendar_delete_calendar(Context& ctx) {
    require_calendar(false);
    EKCalendar* c = [event_store() calendarWithIdentifier:ns(ctx.args.required(0, "id"))];  // nur per ID, nie per Titel
    if (!c) throw Error(err::PimNotFound, "Kalender nicht gefunden", json::object({{"id", json::quote(ctx.args.text(0))}}));
    NSError* err = nil;
    if (![event_store() removeCalendar:c commit:YES error:&err])
        throw Error(err::PimSaveFailed, "Kalender nicht gelöscht: " + utf8(err.localizedDescription));
    set_text(ctx.result, "");
}

void calendar_reset(Context& ctx) {
    [event_store() reset];
    set_text(ctx.result, "");
}

// ================================================================== Kontakte
struct LabelName {
    NSString* label;
    const char* name;
};

const std::vector<LabelName>& labels() {
    static const std::vector<LabelName> l = {
        {CNLabelHome, "home"},
        {CNLabelWork, "work"},
        {CNLabelOther, "other"},
        {CNLabelSchool, "school"},
        {CNLabelPhoneNumberMobile, "mobile"},
        {CNLabelPhoneNumberiPhone, "iphone"},
        {CNLabelPhoneNumberMain, "main"},
        {CNLabelPhoneNumberHomeFax, "homeFax"},
        {CNLabelPhoneNumberWorkFax, "workFax"},
        {CNLabelPhoneNumberOtherFax, "otherFax"},
        {CNLabelPhoneNumberPager, "pager"},
        {CNLabelEmailiCloud, "icloud"},
        {CNLabelURLAddressHomePage, "homepage"},
    };
    return l;
}

std::string label_type(NSString* l) {
    if (!l) return {};
    for (const auto& x : labels())
        if ([l isEqualToString:x.label]) return x.name;
    return utf8(l);  // eigene Bezeichnung
}

NSString* label_in(const std::string& t) {
    if (t.empty()) return nil;
    for (const auto& x : labels())
        if (utf::to_lower_ascii(t) == utf::to_lower_ascii(x.name)) return x.label;
    return ns(t);
}

std::string label_text(NSString* l) { return l ? utf8([CNLabeledValue localizedStringForLabel:l]) : std::string(); }

NSArray<id<CNKeyDescriptor>>* contact_keys() {
    return @[
        CNContactIdentifierKey, CNContactTypeKey, CNContactGivenNameKey, CNContactFamilyNameKey, CNContactMiddleNameKey,
        CNContactNamePrefixKey, CNContactNameSuffixKey, CNContactNicknameKey, CNContactOrganizationNameKey,
        CNContactDepartmentNameKey, CNContactJobTitleKey, CNContactEmailAddressesKey, CNContactPhoneNumbersKey,
        CNContactPostalAddressesKey, CNContactUrlAddressesKey, CNContactBirthdayKey,
        [CNContactFormatter descriptorForRequiredKeysForStyle:CNContactFormatterStyleFullName]
    ];
}

std::string birthday_text(NSDateComponents* b) {
    if (!b || b.month == NSDateComponentUndefined || b.day == NSDateComponentUndefined) return {};
    char buf[16];
    if (b.year == NSDateComponentUndefined)
        std::snprintf(buf, sizeof buf, "--%02ld-%02ld", static_cast<long>(b.month), static_cast<long>(b.day));
    else
        std::snprintf(buf, sizeof buf, "%04ld-%02ld-%02ld", static_cast<long>(b.year), static_cast<long>(b.month),
                      static_cast<long>(b.day));
    return buf;
}

std::string contact_json(CNContact* c) {
    std::vector<std::string> emails, phones, addresses, urls;
    for (CNLabeledValue<NSString*>* v in c.emailAddresses)
        emails.push_back(json::object({{"type", json::quote(label_type(v.label))}, {"label", json::quote(label_text(v.label))}, {"value", q(v.value)}}));
    for (CNLabeledValue<CNPhoneNumber*>* v in c.phoneNumbers)
        phones.push_back(json::object(
            {{"type", json::quote(label_type(v.label))}, {"label", json::quote(label_text(v.label))}, {"value", q(v.value.stringValue)}}));
    for (CNLabeledValue<CNPostalAddress*>* v in c.postalAddresses) {
        CNPostalAddress* a = v.value;
        addresses.push_back(json::object(
            {{"type", json::quote(label_type(v.label))},
             {"label", json::quote(label_text(v.label))},
             {"street", q(a.street)},
             {"postalCode", q(a.postalCode)},
             {"city", q(a.city)},
             {"state", q(a.state)},
             {"country", q(a.country)},
             {"isoCountryCode", q(a.ISOCountryCode)},
             {"formatted", q([CNPostalAddressFormatter stringFromPostalAddress:a style:CNPostalAddressFormatterStyleMailingAddress])}}));
    }
    for (CNLabeledValue<NSString*>* v in c.urlAddresses)
        urls.push_back(json::object({{"type", json::quote(label_type(v.label))}, {"label", json::quote(label_text(v.label))}, {"value", q(v.value)}}));
    return json::object({{"id", q(c.identifier)},
                         {"type", json::quote(c.contactType == CNContactTypeOrganization ? "organization" : "person")},
                         {"fullName", q([CNContactFormatter stringFromContact:c style:CNContactFormatterStyleFullName])},
                         {"namePrefix", q(c.namePrefix)},
                         {"givenName", q(c.givenName)},
                         {"middleName", q(c.middleName)},
                         {"familyName", q(c.familyName)},
                         {"nameSuffix", q(c.nameSuffix)},
                         {"nickname", q(c.nickname)},
                         {"organization", q(c.organizationName)},
                         {"department", q(c.departmentName)},
                         {"jobTitle", q(c.jobTitle)},
                         {"birthday", json::quote(birthday_text(c.birthday))},
                         {"emails", json::array(emails)},
                         {"phones", json::array(phones)},
                         {"addresses", json::array(addresses)},
                         {"urls", json::array(urls)}});
}

CNContact* find_contact(const std::string& id) {
    NSError* err = nil;
    CNContact* c = [contact_store() unifiedContactWithIdentifier:ns(id) keysToFetch:contact_keys() error:&err];
    if (!c) throw Error(err::PimNotFound, "Kontakt nicht gefunden", json::object({{"id", json::quote(id)}}));
    return c;
}

CNGroup* find_group(const std::string& id) {
    NSError* err = nil;
    for (CNGroup* g in [contact_store() groupsMatchingPredicate:nil error:&err])
        if ([g.identifier isEqualToString:ns(id)] || [g.name isEqualToString:ns(id)]) return g;
    throw Error(err::PimNotFound, "Gruppe nicht gefunden", json::object({{"gruppe", json::quote(id)}}));
}

const char* container_type(CNContainerType t) {
    switch (t) {
        case CNContainerTypeLocal: return "local";
        case CNContainerTypeExchange: return "exchange";
        case CNContainerTypeCardDAV: return "cardDAV";
        default: return "unassigned";
    }
}

// Konto ("Container") nach ID oder Name; leer → nil (Standardkonto, oft iCloud)
NSString* container_id(const Value& opts) {
    const Value* c = member(opts, "container");
    if (!c || c->text().empty()) return nil;
    NSError* err = nil;
    NSString* k = ns(c->text());
    for (CNContainer* x in [contact_store() containersMatchingPredicate:nil error:&err])
        if ([x.identifier isEqualToString:k] || [x.name isEqualToString:k]) return x.identifier;
    throw Error(err::PimNotFound, "Kontaktkonto nicht gefunden", json::object({{"container", json::quote(c->text())}}));
}

// GFM ( "Contacts.Containers" ) – Konten: [{id, name, type (local|cardDAV|exchange), default}]
void contacts_containers(Context& ctx) {
    require_contacts();
    NSError* err = nil;
    NSString* def = contact_store().defaultContainerIdentifier;
    std::vector<std::string> items;
    for (CNContainer* x in [contact_store() containersMatchingPredicate:nil error:&err])
        items.push_back(json::object({{"id", q(x.identifier)},
                                      {"name", q(x.name)},
                                      {"type", json::quote(container_type(x.type))},
                                      {"default", json::boolean([x.identifier isEqualToString:def])}}));
    set_text(ctx.result, json::array(items));
}

// GFM ( "Contacts.List" { ; optionen } ) – optionen: query (Name), group (ID/Name), ids, limit, offset
void contacts_list(Context& ctx) {
    require_contacts();
    const Value opts = parse_json_object(ctx.args.text(0), "optionen");
    CNContactFetchRequest* r = [[CNContactFetchRequest alloc] initWithKeysToFetch:contact_keys()];
    r.sortOrder = CNContactSortOrderUserDefault;
    if (const Value* x = member(opts, "query")) {
        r.predicate = [CNContact predicateForContactsMatchingName:ns(x->text())];
    } else if (const Value* g = member(opts, "group")) {
        r.predicate = [CNContact predicateForContactsInGroupWithIdentifier:find_group(g->text()).identifier];
    } else if (const Value* ids = member(opts, "ids")) {
        NSMutableArray<NSString*>* list = [NSMutableArray array];
        for (const Value& x : ids->items) [list addObject:ns(x.text())];
        r.predicate = [CNContact predicateForContactsWithIdentifiers:list];
    }
    const Value* lim = member(opts, "limit");
    const Value* off = member(opts, "offset");
    const long long limit = lim ? lim->integer(0) : 0;
    const long long offset = off ? off->integer(0) : 0;
    std::vector<std::string> items;
    __block long long index = 0;
    __block std::vector<std::string>* out = &items;
    NSError* err = nil;
    const BOOL ok = [contact_store() enumerateContactsWithFetchRequest:r
                                                                error:&err
                                                           usingBlock:^(CNContact* c, BOOL* stop) {
                                                             if (index++ < offset) return;
                                                             out->push_back(contact_json(c));
                                                             if (limit > 0 && static_cast<long long>(out->size()) >= limit) *stop = YES;
                                                           }];
    if (!ok) throw Error(err::PimFetchFailed, "Kontakte nicht lesbar: " + utf8(err.localizedDescription));
    set_text(ctx.result, json::array(items));
}

void contacts_get(Context& ctx) {
    require_contacts();
    set_text(ctx.result, contact_json(find_contact(ctx.args.required(0, "id"))));
}

void contacts_groups(Context& ctx) {
    require_contacts();
    NSError* err = nil;
    std::vector<std::string> items;
    for (CNGroup* g in [contact_store() groupsMatchingPredicate:nil error:&err])
        items.push_back(json::object({{"id", q(g.identifier)}, {"name", q(g.name)}}));
    set_text(ctx.result, json::array(items));
}

// Liste beschrifteter Werte: ["a@b.de", …] oder [{"type":"work","value":"…"}, …]
template <typename Make>
NSArray* labeled(const Value& list, Make make) {
    NSMutableArray* out = [NSMutableArray array];
    for (const Value& x : list.items) {
        if (x.is(Value::Type::Object)) {
            const Value* v = member(x, "value");
            const Value* t = member(x, "type");
            if (!v) continue;
            [out addObject:[CNLabeledValue labeledValueWithLabel:label_in(t ? t->text() : "") value:make(v->text())]];
        } else if (!x.text().empty()) {
            [out addObject:[CNLabeledValue labeledValueWithLabel:nil value:make(x.text())]];
        }
    }
    return out;
}

// GFM ( "Contacts.Save" ; kontakt { ; optionen } ) – ohne id neu, mit id ändern (nur angegebene Felder);
// optionen.group: neuen Kontakt dieser Gruppe hinzufügen
void contacts_save(Context& ctx) {
    require_contacts();
    const Value k = parse_json_object(ctx.args.required(0, "kontakt"), "kontakt");
    const Value opts = parse_json_object(ctx.args.text(1), "optionen");
    const Value* idValue = member(k, "id");
    const bool isNew = !idValue || idValue->text().empty();
    CNMutableContact* c = isNew ? [[CNMutableContact alloc] init] : [find_contact(idValue->text()) mutableCopy];
    struct Field {
        const char* key;
        void (^set)(NSString*);
    };
    const Field fields[] = {
        {"namePrefix", ^(NSString* s) { c.namePrefix = s; }},     {"givenName", ^(NSString* s) { c.givenName = s; }},
        {"middleName", ^(NSString* s) { c.middleName = s; }},     {"familyName", ^(NSString* s) { c.familyName = s; }},
        {"nameSuffix", ^(NSString* s) { c.nameSuffix = s; }},     {"nickname", ^(NSString* s) { c.nickname = s; }},
        {"organization", ^(NSString* s) { c.organizationName = s; }}, {"department", ^(NSString* s) { c.departmentName = s; }},
        {"jobTitle", ^(NSString* s) { c.jobTitle = s; }},
    };
    for (const Field& f : fields)
        if (const Value* x = member(k, f.key)) f.set(text_in(x->text()));
    if (const Value* x = member(k, "type")) c.contactType = x->text() == "organization" ? CNContactTypeOrganization : CNContactTypePerson;
    if (const Value* x = member(k, "emails")) c.emailAddresses = labeled(*x, ^id(const std::string& s) { return ns(s); });
    if (const Value* x = member(k, "phones"))
        c.phoneNumbers = labeled(*x, ^id(const std::string& s) { return [CNPhoneNumber phoneNumberWithStringValue:ns(s)]; });
    if (const Value* x = member(k, "urls")) c.urlAddresses = labeled(*x, ^id(const std::string& s) { return ns(s); });
    if (const Value* x = member(k, "addresses")) {
        NSMutableArray* list = [NSMutableArray array];
        for (const Value& a : x->items) {
            CNMutablePostalAddress* p = [[CNMutablePostalAddress alloc] init];
            if (const Value* v = member(a, "street")) p.street = text_in(v->text());
            if (const Value* v = member(a, "postalCode")) p.postalCode = ns(v->text());
            if (const Value* v = member(a, "city")) p.city = ns(v->text());
            if (const Value* v = member(a, "state")) p.state = ns(v->text());
            if (const Value* v = member(a, "country")) p.country = ns(v->text());
            if (const Value* v = member(a, "isoCountryCode")) p.ISOCountryCode = ns(v->text());
            const Value* t = member(a, "type");
            [list addObject:[CNLabeledValue labeledValueWithLabel:label_in(t ? t->text() : "") value:p]];
        }
        c.postalAddresses = list;
    }
    if (const Value* x = member(k, "birthday")) {
        if (x->text().empty()) {
            c.birthday = nil;
        } else {
            datetime::Parts p;
            if (!datetime::parse(x->text(), p)) throw Error(err::InvalidParameter, "birthday: Datum nicht lesbar");
            NSDateComponents* b = [[NSDateComponents alloc] init];
            b.year = p.year, b.month = p.month, b.day = p.day;
            c.birthday = b;
        }
    }
    CNSaveRequest* req = [[CNSaveRequest alloc] init];
    if (isNew) {
        [req addContact:c toContainerWithIdentifier:container_id(opts)];
        if (const Value* g = member(opts, "group")) [req addMember:c toGroup:find_group(g->text())];
    } else {
        [req updateContact:c];
    }
    NSError* err = nil;
    if (![contact_store() executeSaveRequest:req error:&err])
        throw Error(err::PimSaveFailed, "Kontakt nicht gespeichert: " + utf8(err.localizedDescription));
    set_text(ctx.result, contact_json(find_contact(utf8(c.identifier))));
}

void contacts_delete(Context& ctx) {
    require_contacts();
    CNMutableContact* c = [find_contact(ctx.args.required(0, "id")) mutableCopy];
    CNSaveRequest* req = [[CNSaveRequest alloc] init];
    [req deleteContact:c];
    NSError* err = nil;
    if (![contact_store() executeSaveRequest:req error:&err])
        throw Error(err::PimSaveFailed, "Kontakt nicht gelöscht: " + utf8(err.localizedDescription));
    set_text(ctx.result, "");
}

void contacts_create_group(Context& ctx) {
    require_contacts();
    CNMutableGroup* g = [[CNMutableGroup alloc] init];
    g.name = ns(ctx.args.required(0, "name"));
    const Value opts = parse_json_object(ctx.args.text(1), "optionen");
    CNSaveRequest* req = [[CNSaveRequest alloc] init];
    [req addGroup:g toContainerWithIdentifier:container_id(opts)];
    NSError* err = nil;
    if (![contact_store() executeSaveRequest:req error:&err])
        throw Error(err::PimSaveFailed, "Gruppe nicht angelegt: " + utf8(err.localizedDescription));
    set_text(ctx.result, json::object({{"id", q(g.identifier)}, {"name", q(g.name)}}));
}

void contacts_delete_group(Context& ctx) {
    require_contacts();
    NSError* err = nil;
    CNGroup* found = nil;
    for (CNGroup* g in [contact_store() groupsMatchingPredicate:nil error:&err])
        if ([g.identifier isEqualToString:ns(ctx.args.required(0, "id"))]) found = g;  // nur per ID
    if (!found) throw Error(err::PimNotFound, "Gruppe nicht gefunden", json::object({{"id", json::quote(ctx.args.text(0))}}));
    CNSaveRequest* req = [[CNSaveRequest alloc] init];
    [req deleteGroup:[found mutableCopy]];
    if (![contact_store() executeSaveRequest:req error:&err])
        throw Error(err::PimSaveFailed, "Gruppe nicht gelöscht: " + utf8(err.localizedDescription));
    set_text(ctx.result, "");
}

// Objective-C-Ausnahmen (NSException) aus EventKit/Contacts/ImageCaptureCore als gFM-Fehler melden,
// statt sie bis FileMaker durchzureichen.
template <void (*F)(Context&)>
void guarded(Context& ctx) {
    std::string reason;
    @try {
        F(ctx);
        return;
    } @catch (NSException* e) {
        reason = utf8(e.name) + ": " + utf8(e.reason);
    }
    throw Error(err::Internal, "macOS meldet eine Ausnahme: " + reason);
}

}  // namespace

void register_pim_module() {
    auto reg = [](const char* name, const char* sig, const char* desc, int mn, int mx, Handler h) {
        register_function({name, sig, desc, mn, mx, "mac", false, h});
    };
    // Kalender (ersetzt MBS Events.*)
    reg("Calendar.Access", "Calendar.Access { ( anfordern ) }",
        "Zugriff auf die Kalender: fullAccess, writeOnly, denied, restricted, notDetermined; mit anfordern = 1 fragt macOS "
        "einmal nach (Rückgabe wait, bis entschieden)",
        0, 1, guarded<calendar_access>);
    reg("Calendar.Calendars", "Calendar.Calendars", "Kalender als JSON-Array (id, title, type, source, color, allowsModify, default)",
        0, 0, guarded<calendar_calendars>);
    reg("Calendar.Sources", "Calendar.Sources", "Kalenderquellen (iCloud, Exchange, Auf meinem Mac …) als JSON-Array", 0, 0,
        guarded<calendar_sources>);
    reg("Calendar.Events", "Calendar.Events ( von ; bis { ; kalender } )",
        "Termine im Zeitraum (höchstens 4 Jahre) als JSON-Array; kalender: ID, Titel oder JSON-Array davon", 2, 3, guarded<calendar_events>);
    reg("Calendar.Event", "Calendar.Event ( id )", "Ein Termin als JSON (id oder eventId)", 1, 1, guarded<calendar_event>);
    reg("Calendar.FindExternal", "Calendar.FindExternal ( externeId )",
        "Termine mit dieser externen ID (wie MBS Events.CalendarItemsWithExternalIdentifier)", 1, 1, guarded<calendar_find_external>);
    reg("Calendar.Save", "Calendar.Save ( termin { ; optionen } )",
        "Legt einen Termin an (ohne id) oder ändert ihn: calendarId, title, location, notes, url, start, end, allDay, timeZone, "
        "alarms; optionen.span = future für Folgetermine; Rückgabe: Termin als JSON",
        1, 2, guarded<calendar_save>);
    reg("Calendar.Delete", "Calendar.Delete ( id { ; optionen } )", "Löscht einen Termin (optionen.span = future)", 1, 2,
        guarded<calendar_delete>);
    reg("Calendar.CreateCalendar", "Calendar.CreateCalendar ( name { ; optionen } )",
        "Legt einen Kalender an (optionen.source, optionen.color #RRGGBB); Rückgabe: Kalender als JSON", 1, 2, guarded<calendar_create>);
    reg("Calendar.DeleteCalendar", "Calendar.DeleteCalendar ( id )", "Löscht einen Kalender samt Terminen (nur per ID)", 1, 1,
        guarded<calendar_delete_calendar>);
    reg("Calendar.Reset", "Calendar.Reset", "Verwirft zwischengespeicherte Kalenderdaten (nach Änderungen von außen)", 0, 0,
        guarded<calendar_reset>);
    // Kontakte (ersetzt MBS Addressbook.*)
    reg("Contacts.Access", "Contacts.Access { ( anfordern ) }",
        "Zugriff auf die Kontakte: fullAccess, denied, restricted, notDetermined; mit anfordern = 1 fragt macOS einmal nach", 0, 1,
        guarded<contacts_access>);
    reg("Contacts.List", "Contacts.List { ( optionen ) }",
        "Kontakte als JSON-Array (Namen, Firma, E-Mail, Telefon, Adressen, URLs, Geburtstag); optionen: query, group, ids, "
        "limit, offset",
        0, 1, guarded<contacts_list>);
    reg("Contacts.Get", "Contacts.Get ( id )", "Ein Kontakt als JSON", 1, 1, guarded<contacts_get>);
    reg("Contacts.Groups", "Contacts.Groups", "Kontaktgruppen als JSON-Array (id, name)", 0, 0, guarded<contacts_groups>);
    reg("Contacts.Save", "Contacts.Save ( kontakt { ; optionen } )",
        "Legt einen Kontakt an (ohne id) oder ändert ihn; optionen.group fügt einen neuen Kontakt einer Gruppe hinzu, "
        "optionen.container wählt das Konto (sonst Standardkonto)",
        1, 2,
        guarded<contacts_save>);
    reg("Contacts.Delete", "Contacts.Delete ( id )", "Löscht einen Kontakt", 1, 1, guarded<contacts_delete>);
    reg("Contacts.Containers", "Contacts.Containers", "Kontaktkonten als JSON-Array (id, name, type, default)", 0, 0,
        guarded<contacts_containers>);
    reg("Contacts.CreateGroup", "Contacts.CreateGroup ( name { ; optionen } )",
        "Legt eine Kontaktgruppe an (optionen.container wählt das Konto)", 1, 2, guarded<contacts_create_group>);
    reg("Contacts.DeleteGroup", "Contacts.DeleteGroup ( id )", "Löscht eine Kontaktgruppe (nur per ID; Kontakte bleiben)", 1, 1,
        guarded<contacts_delete_group>);
}

}  // namespace gfm
