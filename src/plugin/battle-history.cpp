#include "battle-history.hpp"
#include "kit.hpp"
#include "selection-service.hpp"
#include "../core/i18n.hpp"

#include <QDir>
#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryFile>

namespace pbk {

QString defaultHistoryFolder()
{
	QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
	if (pictures.isEmpty())
		pictures = QDir::home().filePath("Pictures");
	return QDir(pictures).filePath("CBKit");
}

static QString settingsPath()
{
	return QString::fromStdString(Kit::get().dbPath) + ".history.ini";
}

HistorySettings loadHistorySettings()
{
	QSettings file(settingsPath(), QSettings::IniFormat);
	HistorySettings s;
	s.enabled = file.value("enabled", true).toBool();
	s.includeName = file.value("includeName", false).toBool();
	s.folder = file.value("folder").toString();
	if (!QDir::isAbsolutePath(s.folder))
		s.folder = defaultHistoryFolder();
	return s;
}

bool saveHistorySettings(const HistorySettings &s)
{
	QSettings file(settingsPath(), QSettings::IniFormat);
	file.setValue("enabled", s.enabled);
	file.setValue("includeName", s.includeName);
	file.setValue("folder", s.folder);
	file.sync();
	if (file.status() != QSettings::NoError)
		return false;
	Kit::get().history = s;
	SelectionService::get().refresh();
	return true;
}

std::optional<BattleCard> captureBattleCard(Outcome outcome)
{
	const HistorySettings &s = Kit::get().history;
	auto &service = SelectionService::get();
	if (!s.enabled || service.settings().bothSix)
		return std::nullopt;
	auto team = service.lists();
	if (!s.includeName)
		team.oppName.reset();
	return BattleCard{s, QDateTime::currentDateTime(), team, service.oppMarks(team), outcome};
}

namespace {

QImage view(const std::shared_ptr<const sel::Image> &image)
{
	if (!image || image->empty())
		return {};
	return QImage(image->rgba.data(), image->w, image->h, image->w * 4, QImage::Format_RGBA8888);
}

QImage renderCard(const BattleCard &card, const RecordState &record)
{
	const auto &team = card.team;
	QImage image(1104, 640, QImage::Format_RGB32);
	QPainter painter(&image);
	painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
	const QColor white("#F5F8FF"), muted("#A5B4D0"), blue("#66D5FF"), coral("#FF928F");
	const QColor accent = card.outcome == Outcome::Win    ? QColor("#60E5BC")
			      : card.outcome == Outcome::Loss ? coral
							      : QColor("#FFD478");
	QLinearGradient background(0, 0, image.width(), image.height());
	background.setColorAt(0, QColor("#172842"));
	background.setColorAt(1, QColor("#0A1022"));
	painter.fillRect(image.rect(), background);
	auto label = [&](const QRect &box, const QString &text, int size, QColor color, int align = Qt::AlignLeft) {
		QFont font = painter.font();
		font.setPixelSize(size);
		font.setWeight(size >= 24 ? QFont::Bold : QFont::Medium);
		painter.setFont(font);
		painter.setPen(color);
		painter.drawText(box, align | Qt::AlignVCenter, text);
	};
	auto panel = [&](QRect rect, QColor color, int radius) {
		painter.setPen(Qt::NoPen);
		painter.setBrush(color);
		painter.drawRoundedRect(rect, radius, radius);
	};

	panel({42, 32, 164, 74}, accent, 15);
	label({42, 32, 164, 74}, QString::fromLatin1(outcomeKey(card.outcome)).toUpper(), 38, QColor("#0B192A"),
	      Qt::AlignCenter);
	label({230, 28, 540, 44}, card.time.toString("yyyy.MM.dd   HH:mm:ss"), 31, white);
	label({230, 76, 460, 32}, team.picks == 4 ? tl("ダブルバトル") : tl("シングルバトル"), 21, muted);
	label({722, 29, 340, 30}, tl("今日の勝敗"), 19, muted, Qt::AlignRight);
	label({650, 59, 412, 52}, QString::fromStdString(record.text()), 30, white, Qt::AlignRight);
	painter.fillRect(42, 134, 1020, 2, QColor("#34465F"));

	const auto &profile = sel::championsSingleProfile();
	for (bool own : {true, false}) {
		const int y = own ? 158 : 397;
		const QColor color = own ? blue : coral;
		const auto &strip = own ? (team.ownWithItems ? team.ownWithItems : team.own) : team.opp;
		const QImage row = view(strip);
		const int width = own ? profile.ownCellW : profile.oppCellW;
		const int count = own ? team.ownChosen : int(card.marks.size());
		painter.fillRect(42, y + 8, 5, 28, color);
		label({61, y, 185, 44}, own ? tl("自分の構築") : tl("相手の構築"), 26, white);
		if (!own && card.settings.includeName) {
			if (team.oppName)
				painter.drawImage(QPoint(254, y + (44 - team.oppName->h) / 2), view(team.oppName));
			else
				label({254, y, 400, 44}, tl("相手名を取得できませんでした"), 19, muted);
		}
		QString info = own ? tl("選出順") : tl("登場順（手動）");
		if (row.isNull())
			info = tl("未取得");
		else if (own && !count)
			info = tl("選出未確認");
		else
			info += QString("   %1 / %2").arg(count).arg(team.picks);
		label({668, y, 394, 44}, info, 21, muted, Qt::AlignRight);

		std::array<int, 6> order{};
		if (!own) {
			for (int i = 0; i < count; ++i)
				if (card.marks[i] >= 0 && card.marks[i] < 6)
					order[card.marks[i]] = i + 1;
		}
		// The personal strip has already moved picks (and their items) to the front.
		// Restore team order by destination slot, keeping the pick number on that slot.
		for (int i = 0; i < 6; ++i) {
			const int slot = own ? team.ownSlots[i] : i;
			const int number = own ? (i < count ? i + 1 : 0) : order[i];
			const int x = 42 + 172 * slot;
			const QRect frame(x, y + 59, 160, 140);
			panel(frame, number ? color : QColor("#34435B"), 14);
			const QRect inner = frame.adjusted(4, 4, -4, -4);
			if (!row.isNull()) {
				QPainterPath clip;
				clip.addRoundedRect(inner, 10, 10);
				painter.save();
				painter.setClipPath(clip);
				painter.drawImage(inner, row, QRect(i * (width + profile.gap), 0, width, row.height()));
				painter.restore();
			} else {
				label(frame, "—", 28, muted, Qt::AlignCenter);
			}
			if (number) {
				QRect badge(x + 7, y + 49, 36, 36);
				panel(badge, color, 10);
				label(badge, QString::number(number), 24, QColor("#081426"), Qt::AlignCenter);
			}
		}
	}
	painter.end();
	return image;
}

// The temporary file is in the destination directory. Only publish fully written images;
// rename refuses to replace a pre-existing card (including another OBS instance's).
QString saveCard(const BattleCard &card, const RecordState &record)
{
	QDir dir(card.settings.folder);
	if (!dir.isAbsolute() || !dir.mkpath("."))
		return {};
	QTemporaryFile temp(dir.filePath(".cbkit-XXXXXX"));
	if (!temp.open() || !renderCard(card, record).save(&temp, "PNG") || !temp.flush())
		return {};
	temp.close();
	const QString base = "CBKit_" + card.time.toString("yyyy-MM-dd_HH-mm-ss") + "_" +
			     QString::fromLatin1(outcomeKey(card.outcome)).toUpper();
	for (int i = 1; i <= 999; ++i) {
		const QString name = base + (i == 1 ? QString() : "_" + QString::number(i)) + ".png";
		const QString path = dir.filePath(name);
		if (QFile::exists(path))
			continue;
		if (temp.rename(path)) {
			temp.setAutoRemove(false);
			return name;
		}
		if (!QFile::exists(path))
			break;
	}
	return {};
}

} // namespace

void queueBattleCard(const BattleCard &card, const RecordState &record)
{
	Kit::get().historyPool.start([card, record] {
		QString message;
		if (!card.team.opp && !card.team.own) {
			message = tl("選出一覧を取得できなかったため、対戦画像は保存していません");
		} else {
			const QString name = saveCard(card, record);
			message = name.isEmpty()
					  ? tl("対戦画像を保存できませんでした。保存先と空き容量を確認してください")
					  : QString(tl("対戦画像を保存しました：%1")).arg(name);
		}
		Kit::get().postToUi([message] { emit Kit::get().events->historyNotice(message); });
	});
}

} // namespace pbk
