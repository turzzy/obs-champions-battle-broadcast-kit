#include "theme.hpp"
#include "../core/i18n.hpp"

#include <obs.h>

#include <QBrush>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <vector>

namespace pbk::theme {

namespace {
const QStringList kFamilies{"Hiragino Sans", "Hiragino Kaku Gothic ProN", "Yu Gothic UI", "Meiryo",
			    "Noto Sans CJK JP", "Noto Sans JP", "sans-serif"};
}

QFont font(int pixelSize, bool bold)
{
	QFont f;
	f.setFamilies(kFamilies);
	f.setPixelSize(std::max(1, pixelSize));
	f.setBold(bold);
	f.setStyleStrategy(QFont::PreferAntialias);
	return f;
}

QString defaultNumberFace()
{
#if defined(__APPLE__)
	return QStringLiteral("Avenir Next");
#elif defined(_WIN32)
	return QStringLiteral("Segoe UI Black");
#else
	return QStringLiteral("DejaVu Sans");
#endif
}

QString defaultNumberStyle()
{
#if defined(__APPLE__)
	return QStringLiteral("Heavy Italic");
#elif defined(_WIN32)
	return QStringLiteral("Black Italic");
#else
	return QStringLiteral("Bold Oblique");
#endif
}

QFont font(const Style &st, int pixelSize, bool bold)
{
	QFont f = font(static_cast<int>(pixelSize * std::clamp(st.scalePercent, 10, 400) / 100.0), bold || st.bold);
	if (!st.face.isEmpty()) {
		QStringList fam{st.face}; // characters the chosen font lacks (e.g. Japanese) come from the built-in fonts
		for (const QString &x : kFamilies)
			if (x != st.face)
				fam << x;
		f.setFamilies(fam);
	}
	f.setItalic(st.italic);
	return f;
}

namespace {

QImage blank(int w, int h)
{
	QImage img(std::max(1, w), std::max(1, h), QImage::Format_ARGB32_Premultiplied);
	img.fill(Qt::transparent);
	return img;
}

QBrush gradient(const QRectF &r, const QColor &from, const QColor &to)
{
	if (from == to)
		return QBrush(from);
	QLinearGradient g(r.left(), 0, r.right(), 0);
	g.setColorAt(0, from);
	g.setColorAt(1, to);
	return QBrush(g);
}

// Faint diagonal light band across a panel area (as on the game's cards).
void drawStripe(QPainter &p, const QRectF &area, const QPainterPath &clip, bool mirrored)
{
	const double h = area.height(), bw = std::max(6.0, h * 0.45), slant = h * 0.4;
	const double x0 = mirrored ? area.right() - area.width() * 0.16 - bw : area.left() + area.width() * 0.16;
	QPainterPath band;
	band.moveTo(x0 + slant, area.top());
	band.lineTo(x0 + slant + bw, area.top());
	band.lineTo(x0 + bw, area.bottom());
	band.lineTo(x0, area.bottom());
	band.closeSubpath();
	p.save();
	p.setClipPath(clip);
	p.fillPath(band, QColor(255, 255, 255, 30));
	p.restore();
}

QPainterPath panelPath(const QRectF &r, const Style &st)
{
	// The border is centred on the panel's outline, so the panel is inset by half of it (2 px: 1 px).
	const double inset = st.borderWidth > 0 ? st.borderWidth / 2.0 : 0.0;
	const QRectF a = r.adjusted(inset, inset, -inset, -inset);
	const double radius = std::clamp<double>(st.radius, 0.0, std::min(a.width(), a.height()) / 2.0);
	QPainterPath path;
	if (!st.squareCorner || radius <= 0) {
		path.addRoundedRect(a, radius, radius);
		return path;
	}
	// The game's bars: round on the left and at the top right, square at the bottom right.
	const double d = 2 * radius;
	path.moveTo(a.left() + radius, a.top());
	path.lineTo(a.right() - radius, a.top());
	path.arcTo(QRectF(a.right() - d, a.top(), d, d), 90, -90);
	path.lineTo(a.right(), a.bottom());
	path.lineTo(a.left() + radius, a.bottom());
	path.arcTo(QRectF(a.left(), a.bottom() - d, d, d), 270, -90);
	path.lineTo(a.left(), a.top() + radius);
	path.arcTo(QRectF(a.left(), a.top(), d, d), 180, -90);
	path.closeSubpath();
	return path;
}

void drawBorder(QPainter &p, const QPainterPath &path, const Style &st)
{
	if (st.borderWidth <= 0)
		return;
	// Square corners (radius 0) stay square: the default bevel join would cut them off.
	p.setPen(QPen(st.border, st.borderWidth, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
	p.setBrush(Qt::NoBrush);
	p.drawPath(path);
}

void drawPanel(QPainter &p, const QRectF &r, const Style &st)
{
	const QPainterPath path = panelPath(r, st);
	p.fillPath(path, gradient(r, st.background, st.background2));
	// No band on a transparent panel (text only) or under a background image.
	if (st.stripe && st.backgroundImage.isNull() && (st.background.alpha() > 0 || st.background2.alpha() > 0))
		drawStripe(p, r, path, false);
	if (!st.backgroundImage.isNull()) {
		// Scaled to cover the panel (cropped, aspect kept), inside the rounded outline.
		QSizeF sz = QSizeF(st.backgroundImage.size()).scaled(r.size(), Qt::KeepAspectRatioByExpanding);
		p.save();
		p.setClipPath(path);
		p.setRenderHint(QPainter::SmoothPixmapTransform);
		p.drawImage(QRectF(r.center().x() - sz.width() / 2, r.center().y() - sz.height() / 2, sz.width(), sz.height()),
			    st.backgroundImage);
		p.restore();
	}
	drawBorder(p, path, st);
}

QFont numberFont(const Style &st, double px)
{
	QFont f = font(st, static_cast<int>(px), true);
	if (!st.numberFace.isEmpty()) {
		// Characters the number font lacks (勝, 敗) come from the text font, then the built-in fonts.
		QStringList fam{st.numberFace};
		// Segoe UI Black is listed as a weight of "Segoe UI" by some font databases (DirectWrite).
		if (st.numberFace == QLatin1String("Segoe UI Black"))
			fam << QStringLiteral("Segoe UI");
		if (!st.face.isEmpty())
			fam << st.face;
		for (const QString &x : kFamilies)
			fam << x;
		f.setFamilies(fam);
	}
	f.setWeight(static_cast<QFont::Weight>(std::clamp(st.numberWeight, 100, 900)));
	f.setItalic(st.italic || st.numberItalic);
	return f;
}

// Digits (and ':' '.' '-') large, other characters at 60 %, on one baseline, as "20 /20" on the game's bars.
struct ValueRun {
	QString text;
	bool large;
};

std::vector<ValueRun> valueRuns(const QString &s)
{
	std::vector<ValueRun> runs;
	for (const QChar ch : s) {
		const bool large = ch.isDigit() || ch == QLatin1Char(':') || ch == QLatin1Char('.') || ch == QLatin1Char('-');
		if (runs.empty() || runs.back().large != large)
			runs.push_back({QString(), large});
		runs.back().text += ch;
	}
	return runs;
}

double valueWidth(const QString &s, double px, const Style &st)
{
	const QFontMetricsF big(numberFont(st, px)), small(numberFont(st, px * 0.6));
	double w = 0;
	for (const auto &r : valueRuns(s))
		w += (r.large ? big : small).horizontalAdvance(r.text);
	return w + (st.shadow ? std::max(1.0, px * 0.06) : 0.0); // the shadow sticks out to the right
}

// A value: shrinks to fit the width (never cut off), with the drop shadow and the outline under the fill.
void drawValue(QPainter &p, const QRectF &r, const QString &s, double px, const QColor &c, int align,
	       const Style &st)
{
	if (s.isEmpty() || r.width() <= 0)
		return;
	const double fit = valueWidth(s, px, st);
	if (fit > r.width())
		px = std::max(1.0, px * r.width() / fit);
	const QFont big = numberFont(st, px), small = numberFont(st, px * 0.6);
	const QFontMetricsF bm(big), sm(small);
	const double total = valueWidth(s, px, st), d = st.shadow ? std::max(1.0, px * 0.06) : 0.0;
	double x = r.left();
	if (align & Qt::AlignRight)
		x = r.right() - total;
	else if (align & Qt::AlignHCenter)
		x = r.center().x() - total / 2;
	const double y = r.center().y() + bm.capHeight() / 2.0 - d / 2;
	QPainterPath path;
	for (const auto &run : valueRuns(s)) {
		path.addText(x, y, run.large ? big : small, run.text);
		x += (run.large ? bm : sm).horizontalAdvance(run.text);
	}
	p.save();
	if (d > 0)
		p.fillPath(path.translated(d * 0.6, d), st.shadowColor);
	if (st.edgeWidth > 0) {
		p.setPen(QPen(st.edge, st.edgeWidth * 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		p.setBrush(Qt::NoBrush);
		p.drawPath(path);
	}
	p.fillPath(path, c);
	p.restore();
}

// Counter name in a dark rounded tag with a lighter rim (the 「特性」 tag on the game's ability bar).
void drawTag(QPainter &p, const QRectF &r, const QString &name, const QFont &f, const Style &st);

void drawText(QPainter &p, const QRectF &r, const QString &s, const QFont &f, const QColor &c, int align,
	      const Style &st)
{
	QFontMetrics fm(f);
	const QString t = fm.elidedText(s, Qt::ElideRight, static_cast<int>(r.width()));
	if (st.edgeWidth <= 0) {
		p.setFont(f);
		p.setPen(c);
		p.drawText(r, align | Qt::AlignVCenter, t);
		return;
	}
	// Outlined text: the outline is drawn under the fill, so the letters keep their shape.
	const double adv = fm.horizontalAdvance(t);
	double x = r.left();
	if (align & Qt::AlignRight)
		x = r.right() - adv;
	else if (align & Qt::AlignHCenter)
		x = r.center().x() - adv / 2;
	const double y = r.center().y() + (fm.ascent() - fm.descent()) / 2.0;
	QPainterPath path;
	path.addText(x, y, f, t);
	p.save();
	p.setPen(QPen(st.edge, st.edgeWidth * 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	p.setBrush(Qt::NoBrush);
	p.drawPath(path);
	p.setPen(Qt::NoPen);
	p.setBrush(c);
	p.drawPath(path);
	p.restore();
}

void drawTag(QPainter &p, const QRectF &r, const QString &name, const QFont &f, const Style &st)
{
	QPainterPath tag;
	tag.addRoundedRect(r, r.height() / 2, r.height() / 2);
	QLinearGradient g(0, r.top(), 0, r.bottom());
	g.setColorAt(0, st.label.lighter(118));
	g.setColorAt(1, st.label);
	p.fillPath(tag, g);
	QColor rim = st.label.lighter(185);
	rim.setAlpha(st.label.alpha());
	p.save();
	p.setPen(QPen(rim, std::max(1.5, r.height() * 0.05)));
	p.setBrush(Qt::NoBrush);
	p.drawPath(tag);
	p.restore();
	drawText(p, r.adjusted(r.height() * 0.4, 0, -r.height() * 0.4, 0), name, f, st.sub, Qt::AlignHCenter, st);
}

} // namespace

QImage paintScoreboard(const StationState &s, int w, int h, const Style &st)
{
	QImage img = blank(w, h);
	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::TextAntialiasing);
	double scale = h / 72.0;
	int pad = static_cast<int>(kPadding * scale);
	int scoreW = static_cast<int>(64 * scale);
	int centerW = std::max(static_cast<int>(w * 0.22), static_cast<int>(180 * scale));
	int side = (w - centerW) / 2;
	{
		const QRectF all(0, 0, w, h);
		const QPainterPath path = panelPath(all, st);
		const QRectF left(0, 0, w / 2.0, h), right(w / 2.0, 0, w / 2.0, h);
		p.save();
		p.setClipRect(left);
		p.fillPath(path, gradient(left, st.background, st.background2));
		p.setClipRect(right);
		p.fillPath(path, gradient(right, st.rightBackground2, st.rightBackground)); // light at the outer edge
		p.restore();
		if (st.stripe && st.backgroundImage.isNull()) {
			drawStripe(p, QRectF(0, 0, side, h), path, false);
			drawStripe(p, QRectF(w - side, 0, side, h), path, true);
		}
		if (!st.backgroundImage.isNull()) {
			QSizeF sz = QSizeF(st.backgroundImage.size()).scaled(all.size(), Qt::KeepAspectRatioByExpanding);
			p.save();
			p.setClipPath(path);
			p.setRenderHint(QPainter::SmoothPixmapTransform);
			p.drawImage(QRectF((w - sz.width()) / 2, (h - sz.height()) / 2, sz.width(), sz.height()),
				    st.backgroundImage);
			p.restore();
		}
		// The round sits on a dark plate between the two halves.
		const double inset = std::max(2.0, h * 0.14);
		QPainterPath plate;
		plate.addRoundedRect(QRectF(side, inset, centerW, h - 2 * inset), (h - 2 * inset) / 2,
				     (h - 2 * inset) / 2);
		if (st.background != st.rightBackground || st.background2 != st.rightBackground2)
			p.fillPath(plate, QColor(0x14, 0x0F, 0x33, 220));
		drawBorder(p, path, st);
	}
	// Keep the card visible between matches, with the player and score fields empty.
	if (!s.current)
		return img;
	const MatchRow &m = *s.current;
	QFont nameF = font(st, static_cast<int>(28 * scale), true);
	QFont roundF = font(st, static_cast<int>(24 * scale), false);
	// Left player and score.
	QRectF leftName(pad, 0, side - scoreW - 2 * pad, h);
	QRectF leftScore(side - scoreW - pad / 2, 0, scoreW, h);
	QRectF rightScore(w - side + pad / 2, 0, scoreW, h);
	QRectF rightName(w - side + scoreW + pad, 0, side - scoreW - 2 * pad, h);
	// A public X sent by the tournament side sits under the name of the same player; none: the name only.
	QFont xF = font(st, static_cast<int>(18 * scale), false);
	auto drawName = [&](const QRectF &r, const std::string &name, const std::optional<std::string> &x, int align) {
		if (!x || x->empty()) {
			drawText(p, r, QString::fromStdString(name), nameF, st.text, align, st);
			return;
		}
		QRectF top(r.x(), r.y() + h * 0.06, r.width(), h * 0.56);
		QRectF bottom(r.x(), r.y() + h * 0.58, r.width(), h * 0.36);
		drawText(p, top, QString::fromStdString(name), nameF, st.text, align, st);
		drawText(p, bottom, QString::fromStdString(*x), xF, st.sub, align, st);
	};
	drawName(leftName, m.leftName(), m.leftX(), Qt::AlignLeft);
	drawName(rightName, m.rightName(), m.rightX(), Qt::AlignRight);
	drawValue(p, leftScore, QString::number(m.leftScore()), 40 * scale, st.value, Qt::AlignHCenter, st);
	drawValue(p, rightScore, QString::number(m.rightScore()), 40 * scale, st.value, Qt::AlignHCenter, st);
	QString center = QString::fromStdString(m.round);
	QString fmt = QString::fromStdString(m.format);
	center = center.isEmpty() ? fmt : center + "  " + fmt;
	if (m.complete())
		center += tl("  セット終了");
	drawText(p, QRectF(side, 0, centerW, h), center, roundF, st.sub, Qt::AlignHCenter, st);
	// Thin separators between score and centre (the border colour; none without a border or with the plate).
	if (st.borderWidth > 0 && st.background == st.rightBackground && st.background2 == st.rightBackground2)
		p.setPen(QPen(st.border, 2));
	else
		p.setPen(Qt::NoPen);
	p.drawLine(QPointF(side, h * 0.25), QPointF(side, h * 0.75));
	p.drawLine(QPointF(w - side, h * 0.25), QPointF(w - side, h * 0.75));
	return img;
}

QImage paintTitle(const QString &title, const QString &conditions, int w, int h, const Style &st)
{
	QImage img = blank(w, h);
	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::TextAntialiasing);
	drawPanel(p, QRectF(0, 0, w, h), st);
	if (title.trimmed().isEmpty() && conditions.trimmed().isEmpty())
		return img;
	// One line (the bar is 64 px high by default): the title on the left, the conditions after it on the right.
	const double pad = std::max(0, st.borderWidth) + h * 0.3;
	const QFont tf = font(st, static_cast<int>(h * 0.4), true);
	const QFont cf = font(st, static_cast<int>(h * 0.3), false);
	const QRectF area(pad, 0, w - 2 * pad, h);
	if (conditions.trimmed().isEmpty()) {
		drawText(p, area, title, tf, st.text, Qt::AlignLeft, st);
	} else if (title.trimmed().isEmpty()) {
		drawText(p, area, conditions, cf, st.sub, Qt::AlignLeft, st);
	} else {
		const double cw = QFontMetricsF(cf).horizontalAdvance(conditions) + 2, gap = h * 0.6;
		// The conditions keep their width unless the title would get less than 60 %; too long: shortened with "…".
		const double titleW = std::max(area.width() * 0.6, area.width() - gap - cw);
		drawText(p, QRectF(area.left(), 0, titleW, h), title, tf, st.text, Qt::AlignLeft, st);
		drawText(p, QRectF(area.left() + titleW + gap, 0, area.width() - titleW - gap, h), conditions, cf, st.sub,
			 Qt::AlignRight, st);
	}
	return img;
}

QImage paintCounter(const QString &name, int value, int w, int h, const Style &st)
{
	QImage img = blank(w, h);
	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::TextAntialiasing);
	drawPanel(p, QRectF(0, 0, w, h), st);
	const double bw = std::max(0, st.borderWidth);
	const double pad = bw + h * 0.2;
	const QString v = QString::number(value);
	const double valuePx = h * 0.52;
	const double valueW = std::min(valueWidth(v, valuePx, st), w * 0.5);
	const QFont nf = font(st, static_cast<int>(h * 0.28), false);
	// No tag on a fully transparent bar (text only).
	const bool textOnly = st.background.alpha() == 0 && st.background2.alpha() == 0 && st.backgroundImage.isNull();
	if (st.label.alpha() == 0 || textOnly) {
		drawText(p, QRectF(pad, 0, w - 3 * pad - valueW, h), name, nf, st.sub, Qt::AlignLeft, st);
	} else if (!name.isEmpty()) {
		const double tagH = h * 0.64, x0 = bw + h * 0.12;
		const double room = w - x0 - valueW - pad - h * 0.25;
		const double want = std::max(QFontMetricsF(nf).horizontalAdvance(name) + tagH * 1.1, w * 0.4);
		const double tagW = std::max(tagH, std::min(want, room));
		drawTag(p, QRectF(x0, (h - tagH) / 2, tagW, tagH), name, nf, st);
	}
	drawValue(p, QRectF(w - pad - valueW, 0, valueW, h), v, valuePx, st.value, Qt::AlignRight, st);
	return img;
}

QImage paintRecord(const QString &record, int w, int h, const Style &st)
{
	QImage img = blank(w, h);
	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::TextAntialiasing);
	drawPanel(p, QRectF(0, 0, w, h), st);
	const double pad = std::max(0, st.borderWidth) + h * 0.2;
	drawValue(p, QRectF(pad, 0, w - 2 * pad, h), record, h * 0.56, st.value, Qt::AlignHCenter, st);
	return img;
}

QImage paintCard(const QString &caption, int w, int h)
{
	QImage img(std::max(1, w), std::max(1, h), QImage::Format_ARGB32_Premultiplied);
	img.fill(panel());
	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::TextAntialiasing);
	p.setPen(QPen(outline(), std::max(2, h / 180)));
	p.drawRect(QRectF(0, 0, w, h).adjusted(1, 1, -1, -1));
	if (!caption.isEmpty()) {
		QFont f = font(std::max(12, h / 12), true);
		p.setFont(f);
		p.setPen(primary());
		p.drawText(QRectF(0, 0, w, h), Qt::AlignCenter, caption);
	}
	return img;
}

QImage paintCaption(const QString &caption)
{
	const QFont f = font(40);
	QFontMetrics fm(f);
	const int pad = 12;
	QImage img = blank(fm.horizontalAdvance(caption) + 2 * pad, fm.height() + 2 * pad);
	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::TextAntialiasing);
	QPainterPath path;
	path.addText(pad, pad + fm.ascent(), f, caption);
	// A soft dark edge keeps the text readable on any scene behind it.
	p.setPen(QPen(QColor(0, 0, 0, 120), 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	p.setBrush(Qt::NoBrush);
	p.drawPath(path);
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(0xF4, 0xF7, 0xFC, 215));
	p.drawPath(path);
	return img;
}

QImage paintSelectionCaption(const QString &caption)
{
	const Style st;
	const QFont f = font(st, 80, true);
	const int pad = 24;
	QPainterPath text;
	text.addText(0, 0, f, caption);
	const QRectF bounds = text.boundingRect();
	QImage img = blank(bounds.toAlignedRect().width() + 2 * pad, QFontMetrics(f).height() + 2 * pad);
	text.translate(img.width() / 2.0 - bounds.center().x(), img.height() / 2.0 - bounds.center().y());
	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing);
	p.fillPath(text.translated(3, 5), st.shadowColor);
	p.fillPath(text, st.text);
	return img;
}

} // namespace pbk::theme

namespace pbk {

namespace theme {

double listCornerRadius(int cellH)
{
	return std::max(3.0, cellH * 0.12);
}

QImage roundListCells(const QImage &strip, int cellW, int gap)
{
	QImage out(strip.size(), QImage::Format_RGBA8888);
	out.fill(Qt::transparent);
	if (strip.isNull() || cellW <= 0)
		return out;
	QPainter p(&out);
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(Qt::NoPen);
	p.setBrush(QBrush(strip));
	const double r = listCornerRadius(strip.height());
	for (int x = 0; x < strip.width(); x += cellW + gap)
		p.drawRoundedRect(QRectF(x, 0, std::min(cellW, strip.width() - x), strip.height()), r, r);
	return out;
}

QImage paintEmptyListCell(int w, int h)
{
	QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
	img.fill(Qt::transparent);
	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing);
	const double stroke = std::max(2.0, h * 0.025);
	const double r = listCornerRadius(h) - stroke / 2;
	p.setPen(QPen(QColor(0xD7, 0xD0, 0xFF, 210), stroke));
	p.drawRoundedRect(QRectF(stroke / 2, stroke / 2, w - stroke, h - stroke), r, r);
	return img;
}

QImage paintListVeil(int w, int h)
{
	QImage img(std::max(1, w), std::max(1, h), QImage::Format_ARGB32_Premultiplied);
	img.fill(Qt::transparent);
	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(0, 0, 0, 153)); // 60 %
	const double r = listCornerRadius(h);
	p.drawRoundedRect(QRectF(0, 0, w, h), r, r);
	return img;
}

QImage paintPickMark(int w, int h, int order, double labelRatio)
{
	QImage img(std::max(1, w), std::max(1, h), QImage::Format_ARGB32_Premultiplied);
	img.fill(Qt::transparent);
	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::TextAntialiasing);
	const double r = listCornerRadius(h);
	const double t = std::max(2.0, h / 18.0);
	if (order > 0) {
		// A square label tucked into the corner: its outer corner follows the box, the inner one is slightly soft.
		const double d = std::max(14.0, h * labelRatio);
		const double k = d * 0.16;
		QPainterPath label;
		label.moveTo(0, r);
		label.arcTo(QRectF(0, 0, 2 * r, 2 * r), 180, -90);
		label.lineTo(d, 0);
		label.lineTo(d, d - k);
		label.arcTo(QRectF(d - 2 * k, d - 2 * k, 2 * k, 2 * k), 0, -90);
		label.lineTo(0, d);
		label.closeSubpath();
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0x14, 0x17, 0x1E, 240));
		p.drawPath(label);
		p.setPen(Qt::white);
		p.setFont(font(std::max(8, int(d * 0.66)), true));
		p.drawText(QRectF(t * 0.5, t * 0.5, d - t * 0.5, d - t * 0.5), Qt::AlignCenter, QString::number(order));
	}
	p.setPen(QPen(accent(), t));
	p.setBrush(Qt::NoBrush);
	p.drawRoundedRect(QRectF(t / 2, t / 2, w - t, h - t), std::max(0.0, r - t / 2), std::max(0.0, r - t / 2));
	return img;
}

} // namespace theme

TextureImage::~TextureImage()
{
	// Textures must be destroyed on the graphics thread via destroy().
}

void TextureImage::set(const QImage &img)
{
	std::lock_guard<std::mutex> lock(mtx_);
	pending_ = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	dirty_ = true;
}

gs_texture_t *TextureImage::texture()
{
	std::lock_guard<std::mutex> lock(mtx_);
	if (dirty_) {
		dirty_ = false;
		uint32_t w = static_cast<uint32_t>(pending_.width()), h = static_cast<uint32_t>(pending_.height());
		if (tex_ && (w != w_ || h != h_)) {
			gs_texture_destroy(tex_);
			tex_ = nullptr;
		}
		if (w > 0 && h > 0) {
			const uint8_t *bits = pending_.constBits();
			if (!tex_) {
				tex_ = gs_texture_create(w, h, GS_BGRA, 1, &bits, GS_DYNAMIC);
			} else {
				gs_texture_set_image(tex_, bits, static_cast<uint32_t>(pending_.bytesPerLine()), false);
			}
			w_ = w;
			h_ = h;
		}
	}
	return tex_;
}

void TextureImage::destroy()
{
	std::lock_guard<std::mutex> lock(mtx_);
	if (tex_) {
		gs_texture_destroy(tex_);
		tex_ = nullptr;
	}
}

} // namespace pbk
