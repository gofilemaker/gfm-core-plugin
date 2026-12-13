// gFM Core – Bilder zu einer PDF zusammenfügen (eine Seite je Bild), ohne FileMaker und ohne Systembibliothek
//
// Für Scan.Acquire/Scan.Panel unter Windows (macOS nimmt PDFKit). JPEG geht unverändert hinein (DCTDecode),
// Bitmaps werden mit Flate gepackt: schwarz-weiß als 1 Bit, Graustufen als 8 Bit, sonst RGB. Die Seitengröße
// folgt der Auflösung (Pixel / dpi × 72 pt), so dass ein A4-Scan eine A4-Seite ergibt.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace gfm::pdf {

struct ImagePage {
    std::string jpeg;            // JPEG-Datei; wenn gesetzt, gelten width/height/rgba nicht
    int width = 0, height = 0;   // Bitmap in Pixeln
    std::vector<uint8_t> rgba;   // 8 Bit je Kanal, Zeilen von oben; Transparenz wird auf Weiß gelegt
    double dpiX = 72, dpiY = 72;
};

// Breite, Höhe und Farbkanäle aus dem SOF-Segment einer JPEG-Datei; false, wenn keins gefunden wird.
bool jpeg_info(const std::string& jpeg, int& width, int& height, int& components);

// PDF 1.4; wirft gfm::Error (INVALID_PARAMETER), wenn keine Seite oder ein Bild unlesbar ist.
std::string images_to_pdf(const std::vector<ImagePage>& pages, const std::string& producer);

}  // namespace gfm::pdf
