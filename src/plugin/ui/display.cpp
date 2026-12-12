#include "dock.hpp"
#include "../../core/i18n.hpp"

#include "../obs-util.hpp"

#include <obs-module.h>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace pbk {

ObsDisplay::ObsDisplay(QWidget *parent) : QWidget(parent)
{
	setAttribute(Qt::WA_PaintOnScreen);
	setAttribute(Qt::WA_StaticContents);
	setAttribute(Qt::WA_NoSystemBackground);
	setAttribute(Qt::WA_OpaquePaintEvent);
	setAttribute(Qt::WA_DontCreateNativeAncestors);
	setAttribute(Qt::WA_NativeWindow);
	setMinimumSize(160, 90);
	setMouseTracking(false);
}

ObsDisplay::~ObsDisplay()
{
	destroy();
}

void ObsDisplay::setSource(Mode mode, const std::string &uuid)
{
	std::lock_guard<std::mutex> lock(mtx_);
	mode_ = mode;
	uuid_ = uuid;
}

void ObsDisplay::setOverride(std::optional<RenderOverride> ov)
{
	std::lock_guard<std::mutex> lock(mtx_);
	override_ = ov;
}

void ObsDisplay::setRect(std::optional<NormRect> rect)
{
	std::lock_guard<std::mutex> lock(mtx_);
	rect_ = rect;
}

std::optional<std::pair<double, double>> ObsDisplay::toNormalized(const QPoint &p) const
{
	std::lock_guard<std::mutex> lock(mtx_);
	double dpr = devicePixelRatioF();
	double x = p.x() * dpr, y = p.y() * dpr;
	if (picW_ <= 0 || picH_ <= 0)
		return std::nullopt;
	double nx = std::clamp((x - picX_) / picW_, 0.0, 1.0);
	double ny = std::clamp((y - picY_) / picH_, 0.0, 1.0);
	return std::make_pair(nx, ny);
}

void ObsDisplay::create()
{
	if (display_ || !windowHandle() || width() <= 0 || height() <= 0)
		return;
	gs_init_data info = {};
	double dpr = devicePixelRatioF();
	info.cx = static_cast<uint32_t>(width() * dpr);
	info.cy = static_cast<uint32_t>(height() * dpr);
	info.format = GS_BGRA;
	info.zsformat = GS_ZS_NONE;
#if defined(_WIN32)
	info.window.hwnd = reinterpret_cast<HWND>(winId());
#elif defined(__APPLE__)
	info.window.view = reinterpret_cast<id>(winId());
#else
	info.window.id = static_cast<uint32_t>(winId());
	info.window.display = obs_get_nix_platform_display();
#endif
	display_ = obs_display_create(&info, 0xFF1B1B1B);
	if (display_)
		obs_display_add_draw_callback(display_, draw, this);
}

void ObsDisplay::destroy()
{
	if (display_) {
		obs_display_remove_draw_callback(display_, draw, this);
		obs_display_destroy(display_);
		display_ = nullptr;
	}
}

void ObsDisplay::showEvent(QShowEvent *e)
{
	QWidget::showEvent(e);
	QMetaObject::invokeMethod(this, [this] { create(); }, Qt::QueuedConnection);
}

void ObsDisplay::hideEvent(QHideEvent *e)
{
	destroy();
	QWidget::hideEvent(e);
}

void ObsDisplay::resizeEvent(QResizeEvent *e)
{
	QWidget::resizeEvent(e);
	if (display_) {
		double dpr = devicePixelRatioF();
		obs_display_resize(display_, static_cast<uint32_t>(width() * dpr), static_cast<uint32_t>(height() * dpr));
	} else if (isVisible()) {
		create();
	}
}

void ObsDisplay::paintEvent(QPaintEvent *)
{
	if (!display_ && isVisible())
		create();
}

void ObsDisplay::mousePressEvent(QMouseEvent *e)
{
	emit mousePressed(e->pos());
}

void ObsDisplay::mouseMoveEvent(QMouseEvent *e)
{
	emit mouseMoved(e->pos());
}

void ObsDisplay::mouseReleaseEvent(QMouseEvent *e)
{
	emit mouseReleased(e->pos());
}

namespace {

void drawOutline(float x, float y, float w, float h, float t, uint32_t rgba)
{
	gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	struct vec4 col;
	vec4_from_rgba(&col, rgba);
	gs_effect_set_vec4(gs_effect_get_param_by_name(solid, "color"), &col);
	auto bar = [&](float bx, float by, float bw, float bh) {
		gs_matrix_push();
		gs_matrix_translate3f(bx, by, 0.0f);
		while (gs_effect_loop(solid, "Solid"))
			gs_draw_sprite(nullptr, 0, static_cast<uint32_t>(std::max(1.0f, bw)),
				       static_cast<uint32_t>(std::max(1.0f, bh)));
		gs_matrix_pop();
	};
	bar(x, y, w, t);
	bar(x, y + h - t, w, t);
	bar(x, y, t, h);
	bar(x + w - t, y, t, h);
}

} // namespace

void ObsDisplay::draw(void *data, uint32_t cx, uint32_t cy)
{
	auto *self = static_cast<ObsDisplay *>(data);
	Mode mode;
	std::string uuid;
	std::optional<RenderOverride> ov;
	std::optional<NormRect> rect;
	{
		std::lock_guard<std::mutex> lock(self->mtx_);
		mode = self->mode_;
		uuid = self->uuid_;
		ov = self->override_;
		rect = self->rect_;
	}
	if (uuid.empty())
		return;
	obs_source_t *src = obs_get_source_by_uuid(uuid.c_str());
	if (!src)
		return;
	uint32_t sw = obs_source_get_width(src), sh = obs_source_get_height(src);
	if (sw == 0 || sh == 0) {
		obs_source_release(src);
		return;
	}
	double scale = std::min(double(cx) / sw, double(cy) / sh);
	int w = static_cast<int>(sw * scale), h = static_cast<int>(sh * scale);
	int x = (static_cast<int>(cx) - w) / 2, y = (static_cast<int>(cy) - h) / 2;
	{
		std::lock_guard<std::mutex> lock(self->mtx_);
		self->picX_ = x;
		self->picY_ = y;
		self->picW_ = w;
		self->picH_ = h;
	}
	gs_viewport_push();
	gs_projection_push();
	gs_ortho(0.0f, float(sw), 0.0f, float(sh), -100.0f, 100.0f);
	gs_set_viewport(x, y, w, h);
	if (mode == Mode::Processed && ov)
		setRenderOverride(&*ov);
	obs_source_video_render(src);
	setRenderOverride(nullptr);
	gs_projection_pop();
	gs_viewport_pop();
	if (rect && rect->set) {
		gs_viewport_push();
		gs_projection_push();
		gs_ortho(0.0f, float(cx), 0.0f, float(cy), -100.0f, 100.0f);
		gs_set_viewport(0, 0, static_cast<int>(cx), static_cast<int>(cy));
		drawOutline(float(x + rect->x * w), float(y + rect->y * h), float(rect->w * w), float(rect->h * h), 3.0f,
			    0xFFF2BA63);
		gs_projection_pop();
		gs_viewport_pop();
	}
	obs_source_release(src);
}

RectDialog::RectDialog(const QString &title, const std::string &rawUuid, const NormRect &initial, QWidget *parent,
		       const NormRect &preset)
	: QDialog(parent),
	  rect_(initial)
{
	setWindowTitle(title);
	setModal(true);
	resize(720, 520);
	auto *layout = new QVBoxLayout(this);
	auto *hint = new QLabel(
		tl("元映像をドラッグして範囲を指定し、［確定］で保存します。数値は元映像に対する割合（%）です。"),
		this);
	hint->setWordWrap(true);
	layout->addWidget(hint);
	display_ = new ObsDisplay(this);
	display_->setSource(ObsDisplay::Mode::Raw, rawUuid);
	display_->setMinimumSize(480, 270);
	layout->addWidget(display_, 1);
	auto *form = new QHBoxLayout();
	auto spin = [&](const QString &label) {
		auto *s = new QDoubleSpinBox(this);
		s->setRange(0.0, 100.0);
		s->setDecimals(2);
		s->setSingleStep(0.05);
		s->setSuffix(" %");
		form->addWidget(new QLabel(label, this));
		form->addWidget(s);
		connect(s, &QDoubleSpinBox::valueChanged, this, [this, s] { fromSpins(s); });
		return s;
	};
	x_ = spin(tl("左"));
	y_ = spin(tl("上"));
	w_ = spin(tl("幅"));
	h_ = spin(tl("高さ"));
	layout->addLayout(form);
	auto *opts = new QHBoxLayout();
	keepAspect_ = new QCheckBox(tl("縦横比を維持する"), this);
	keepAspect_->setChecked(true);
	keepAspect_->setToolTip(tl("幅と高さを同じ比率で調整します。ドラッグで新しい比率を設定できます。"));
	opts->addWidget(keepAspect_);
	opts->addStretch();
	if (preset.set) {
		auto *reset = new QPushButton(tl("初期位置に戻す"), this);
		reset->setToolTip(tl("名前欄を既定の位置に戻します。"));
		connect(reset, &QPushButton::clicked, this, [this, preset] {
			rect_ = preset;
			aspect_ = rect_.w > 0 ? rect_.h / rect_.w : 1.0;
			display_->setRect(rect_);
			syncSpins();
		});
		opts->addWidget(reset);
	}
	layout->addLayout(opts);
	connect(keepAspect_, &QCheckBox::toggled, this, [this] {
		if (rect_.w > 0)
			aspect_ = rect_.h / rect_.w;
	});
	aspect_ = rect_.set && rect_.w > 0 ? rect_.h / rect_.w : 1.0;
	auto *buttons = new QDialogButtonBox(this);
	buttons->addButton(tl("確定"), QDialogButtonBox::AcceptRole);
	buttons->addButton(tl("キャンセル"), QDialogButtonBox::RejectRole);
	connect(buttons, &QDialogButtonBox::accepted, this, [this] {
		if (rect_.set && rect_.w > 0 && rect_.h > 0)
			accept();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttons);

	connect(display_, &ObsDisplay::mousePressed, this, [this](QPoint p) { dragStart_ = display_->toNormalized(p); });
	auto dragTo = [this](QPoint p) {
		if (!dragStart_)
			return;
		auto cur = display_->toNormalized(p);
		if (!cur)
			return;
		double x0 = std::min(dragStart_->first, cur->first), x1 = std::max(dragStart_->first, cur->first);
		double y0 = std::min(dragStart_->second, cur->second), y1 = std::max(dragStart_->second, cur->second);
		if (x1 - x0 < 0.002 || y1 - y0 < 0.002)
			return;
		rect_ = NormRect{true, x0, y0, x1 - x0, y1 - y0};
		aspect_ = rect_.h / rect_.w;
		display_->setRect(rect_);
		syncSpins();
	};
	connect(display_, &ObsDisplay::mouseMoved, this, dragTo);
	connect(display_, &ObsDisplay::mouseReleased, this, [this, dragTo](QPoint p) {
		dragTo(p);
		dragStart_.reset();
	});
	display_->setRect(rect_);
	syncSpins();
}

NormRect RectDialog::value() const
{
	return rect_;
}

void RectDialog::syncSpins()
{
	for (QDoubleSpinBox *s : {x_, y_, w_, h_})
		s->blockSignals(true);
	x_->setValue(rect_.x * 100.0);
	y_->setValue(rect_.y * 100.0);
	w_->setValue(rect_.w * 100.0);
	h_->setValue(rect_.h * 100.0);
	for (QDoubleSpinBox *s : {x_, y_, w_, h_})
		s->blockSignals(false);
}

void RectDialog::fromSpins(QDoubleSpinBox *changed)
{
	rect_ = NormRect{true, x_->value() / 100.0, y_->value() / 100.0, w_->value() / 100.0, h_->value() / 100.0};
	// Keep the shape: the other side follows the one that was typed (by the ratio taken earlier).
	bool keep = keepAspect_->isChecked() && aspect_ > 0;
	if (keep && changed == w_)
		rect_.h = rect_.w * aspect_;
	else if (keep && changed == h_)
		rect_.w = rect_.h / aspect_;
	if (keep && (changed == w_ || changed == h_)) {
		// Shrink both when the follower would leave the frame, so the ratio still holds.
		double fx = rect_.x + rect_.w > 1.0 ? (1.0 - rect_.x) / rect_.w : 1.0;
		double fy = rect_.y + rect_.h > 1.0 ? (1.0 - rect_.y) / rect_.h : 1.0;
		double f = std::min(fx, fy);
		rect_.w *= f;
		rect_.h *= f;
	}
	if (rect_.x + rect_.w > 1.0)
		rect_.w = 1.0 - rect_.x;
	if (rect_.y + rect_.h > 1.0)
		rect_.h = 1.0 - rect_.y;
	if (!keep && rect_.w > 0)
		aspect_ = rect_.h / rect_.w;
	display_->setRect(rect_);
	if (keep && (changed == w_ || changed == h_))
		syncSpins();
}

} // namespace pbk
