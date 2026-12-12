#include "obs-util.hpp"

#include "kit.hpp"

#include <obs-frontend-api.h>

#include <cstring>
#include <set>

namespace pbk {

std::string uuidOf(obs_source_t *s)
{
	const char *u = s ? obs_source_get_uuid(s) : nullptr;
	return u ? u : "";
}

std::string nameOf(obs_source_t *s)
{
	const char *n = s ? obs_source_get_name(s) : nullptr;
	return n ? n : "";
}

obs_source_t *findSource(const std::string &uuid, const std::string &name)
{
	obs_source_t *s = nullptr;
	if (!uuid.empty())
		s = obs_get_source_by_uuid(uuid.c_str());
	if (!s && !name.empty())
		s = obs_get_source_by_name(name.c_str());
	return s;
}

namespace {

struct WalkCtx {
	const ItemVisitFn *fn;
	std::vector<std::string> path;
	std::set<obs_source_t *> stack;
};

void walkScene(obs_scene_t *scene, WalkCtx &ctx);

bool walkItem(obs_scene_t *, obs_sceneitem_t *item, void *param)
{
	auto &ctx = *static_cast<WalkCtx *>(param);
	if (!obs_sceneitem_visible(item))
		return true;
	obs_source_t *src = obs_sceneitem_get_source(item);
	if (!src)
		return true;
	(*ctx.fn)(item, src, ctx.path);
	obs_scene_t *sub = obs_scene_from_source(src);
	if (!sub)
		sub = obs_group_from_source(src);
	if (sub && !ctx.stack.count(src) && ctx.stack.size() < 16) {
		ctx.stack.insert(src);
		ctx.path.push_back(nameOf(src));
		walkScene(sub, ctx);
		ctx.path.pop_back();
		ctx.stack.erase(src);
	}
	return true;
}

void walkScene(obs_scene_t *scene, WalkCtx &ctx)
{
	obs_scene_enum_items(scene, walkItem, &ctx);
}

} // namespace

void walkVisible(obs_source_t *root, const VisitFn &fn)
{
	if (!root)
		return;
	obs_scene_t *scene = obs_scene_from_source(root);
	if (!scene)
		scene = obs_group_from_source(root);
	if (!scene) {
		fn(root, {});
		return;
	}
	walkVisibleItems(root, [&fn](obs_sceneitem_t *, obs_source_t *src, const std::vector<std::string> &path) {
		fn(src, path);
	});
}

void walkVisibleItems(obs_source_t *root, const ItemVisitFn &fn)
{
	if (!root)
		return;
	obs_scene_t *scene = obs_scene_from_source(root);
	if (!scene)
		scene = obs_group_from_source(root);
	if (!scene)
		return;
	WalkCtx ctx{&fn, {nameOf(root)}, {root}};
	walkScene(scene, ctx);
}

obs_source_t *programScene()
{
	return obs_frontend_get_current_scene();
}

std::vector<std::string> visibleIdsOfType(obs_source_t *root, const char *typeId)
{
	std::vector<std::string> ids;
	walkVisible(root, [&](obs_source_t *s, const std::vector<std::string> &) {
		const char *id = obs_source_get_unversioned_id(s);
		if (id && std::strcmp(id, typeId) == 0)
			ids.push_back(uuidOf(s));
	});
	return ids;
}

std::vector<std::string> programIdsOfType(const char *typeId)
{
	obs_source_t *p = programScene();
	std::vector<std::string> ids = visibleIdsOfType(p, typeId);
	obs_source_release(p);
	return ids;
}

std::vector<SceneInfo> listScenes()
{
	std::vector<SceneInfo> out;
	struct obs_frontend_source_list list = {};
	obs_frontend_get_scenes(&list);
	for (size_t i = 0; i < list.sources.num; ++i)
		out.push_back({uuidOf(list.sources.array[i]), nameOf(list.sources.array[i])});
	obs_frontend_source_list_free(&list);
	return out;
}

std::vector<SourceRef> sourcesOfType(const char *typeId)
{
	std::vector<SourceRef> out;
	struct Ctx {
		const char *type;
		std::vector<SourceRef> *out;
	} ctx{typeId, &out};
	obs_enum_sources(
		[](void *p, obs_source_t *s) {
			auto *c = static_cast<Ctx *>(p);
			const char *id = obs_source_get_unversioned_id(s);
			// A removed source stays enumerable until its last reference is released.
			if (id && std::strcmp(id, c->type) == 0 && !obs_source_removed(s))
				c->out->push_back({uuidOf(s), nameOf(s)});
			return true;
		},
		&ctx);
	return out;
}

std::vector<SourceRef> videoInputs()
{
	std::vector<SourceRef> out;
	obs_enum_sources(
		[](void *p, obs_source_t *s) {
			auto *o = static_cast<std::vector<SourceRef> *>(p);
			uint32_t flags = obs_source_get_output_flags(s);
			const char *id = obs_source_get_unversioned_id(s);
			if ((flags & OBS_SOURCE_VIDEO) && id && std::strncmp(id, "pbk_", 4) != 0 && !obs_source_removed(s))
				o->push_back({uuidOf(s), nameOf(s)});
			return true;
		},
		&out);
	return out;
}

// Reads the frontend transition directly (Kit::transitioning is only a cache set from this value).
bool transitionInProgress()
{
	obs_source_t *t = obs_frontend_get_current_transition();
	bool busy = false;
	if (t) {
		float time = obs_transition_get_time(t);
		busy = time > 0.0f && time < 1.0f;
		obs_source_release(t);
	}
	return busy;
}

} // namespace pbk
