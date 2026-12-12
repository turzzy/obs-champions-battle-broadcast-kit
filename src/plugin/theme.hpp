// Overlay look shared by every public panel (colours from the screen specification).
#pragma once

#include "../core/tournament.hpp"

#include <QColor>
#include <QFont>
#include <QImage>
#include <QString>

#include <graphics/graphics.h>

#include <mutex>

namespace pbk::theme {

inline QColor panel() { return QColor(0x10, 0x1A, 0x2B); }
inline QColor primary() { return QColor(0xF4, 0xF7, 0xFC); }
inline QColor secondary() { return QColor(0xB6, 0xC8, 0xDC); }
inline QColor accent() { return QColor(0x63, 0xBA, 0xF2); }
inline QColor outline() { return QColor(0x36, 0x50, 0x6F); }
constexpr int kRadius = 8;
constexpr int kPadding = 16;

QFont font(int pixelSize, bool bold = false);

// Number font of the default look: a heavy italic sans that ships with the OS (the game's own font is not used).
QString defaultNumberFace();
QString defaultNumberStyle(); // the style name shown in OBS's font picker

// Look of one overlay part, chosen in its source properties (「見た目」). The defaults follow the bars of the game's
// own screens (Pokémon Champions move and ability bars): a violet bar with a white outline, the left corners and
// the top-right corner rounded and the bottom-right corner square, the name in a dark rounded tag, white heavy
// italic numbers with a dark drop shadow. Only colours and shapes are borrowed; no artwork or fonts.
struct Style {
	QString face;                      // font family; empty: the built-in Japanese UI fonts
	bool bold = false, italic = false; // added to the built-in weights
	int scalePercent = 100;            // text size relative to the automatic size (from the height)
	QColor text = QColor(0xFF, 0xFF, 0xFF);  // names, the programme title
	QColor sub = QColor(0xF2, 0xEF, 0xFF);   // counter name, conditions, round, public X
	QColor value = QColor(0xFF, 0xFF, 0xFF); // numbers: scores, counter value, record, clock
	QString numberFace = defaultNumberFace(); // numbers; empty: the text font
	int numberWeight = 900;                   // QFont weight of the numbers
	bool numberItalic = true;
	bool shadow = true;                                  // drop shadow under the numbers
	QColor shadowColor = QColor(0x16, 0x0E, 0x4E, 235); // fixed (not a property)
	QColor edge = QColor(0x1B, 0x14, 0x44, 230); // text outline
	int edgeWidth = 0;                           // px, 0: none
	QColor background = QColor(0x5E, 0x4A, 0xF4);  // left end of the gradient
	QColor background2 = QColor(0x46, 0x34, 0xC6); // right end (the same colour: plain)
	// Match card: the right player's half (mirrored: light at the outer edge).
	QColor rightBackground = QColor(0xC2, 0x3A, 0x66), rightBackground2 = QColor(0x5C, 0x02, 0x25);
	QColor label = QColor(0x3A, 0x2C, 0xB8);     // counter: the tag behind the name (fixed; none on a transparent bar)
	bool stripe = false;               // faint diagonal light band
	QImage backgroundImage;            // over the background colour, scaled to cover the panel
	QColor border = QColor(0xF7, 0xF4, 0xFF, 240);
	int borderWidth = 3;               // px, 0: none
	int radius = 14;                   // corner radius, px
	bool squareCorner = true;          // the bottom-right corner square (the game's bars; fixed)
};
QFont font(const Style &st, int pixelSize, bool bold = false);

QImage paintScoreboard(const StationState &s, int width, int height, const Style &st = Style());
QImage paintTitle(const QString &title, const QString &conditions, int width, int height, const Style &st = Style());
// "7勝3敗" of the personal tally (the record only; the dock shows the rest). Also the RTA timer. Digits are
// large and other characters (勝, 敗, W, L) smaller, as "20 /20" on the game's bars.
QImage paintRecord(const QString &record, int w, int h, const Style &st = Style());
QImage paintCounter(const QString &name, int value, int width, int height, const Style &st = Style());
// Opaque card used for the built-in selection cover and the full-frame covers.
QImage paintCard(const QString &caption, int width, int height);
// Captions painted on transparent textures for the public game view.
QImage paintCaption(const QString &caption);
QImage paintSelectionCaption(const QString &caption);

// 選出一覧の1匹の箱（FB-44）. Each icon is a box with rounded corners; a marked pick gets a rounded frame in the accent
// colour and a dark square label with its order number in white in the top-left corner. The same drawing is used on
// stream and on the dock buttons.
double listCornerRadius(int cellH);
// The strip (icons left to right, cellW wide, gap apart) with each icon's corners made transparent (straight alpha).
QImage roundListCells(const QImage &strip, int cellW, int gap);
QImage paintEmptyListCell(int w, int h);
// A dark veil over one box (the ones not chosen), corners rounded like the box.
QImage paintListVeil(int w, int h);
// The frame of a marked pick and its order label (order 1..; 0: frame only). labelRatio: label size / box height.
QImage paintPickMark(int w, int h, int order, double labelRatio = 0.3);

} // namespace pbk::theme

namespace pbk {

// A CPU image uploaded to a texture on the graphics thread when it changes.
class TextureImage {
public:
	~TextureImage();
	void set(const QImage &img);
	// Graphics thread only. Returns nullptr while empty.
	gs_texture_t *texture();
	uint32_t width() const { return w_; }
	uint32_t height() const { return h_; }
	void destroy(); // graphics thread

private:
	std::mutex mtx_;
	QImage pending_;
	bool dirty_ = false;
	gs_texture_t *tex_ = nullptr;
	uint32_t w_ = 0, h_ = 0;
};

} // namespace pbk
