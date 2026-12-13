// Copyright 2026 mcopt-shade contributors. Apache-2.0.
// GI_PLAYER_WALK_ONLY: the noise of an entity's shadow from placed lamps while it moves (mcopt.shade.ptgi.test.entityShade),
// under the compute filter. GI_PLAYER_MOTION_ONLY's night room (a lamp behind a player-sized box, the wall in front; with
// GI_PW_LAMPS more lamps behind the camera, as there), seen from the same fixed camera. First the room settles without the
// box (the light of each receiver with nothing in the way); then the box stands GI_PW_SETTLE frames (256) at its start, moves
// for GI_PW_MOVE frames (96) and stands GI_PW_HOLD frames (48) at its end. GI_PW_MODE walk (the default) walks it along the
// wall's x at GI_PW_SPEED blocks a frame (.07, a walking player at 60 frames a second); idle keeps it in place and widens its
// box by GI_PW_SWING (.05) on every other frame, as a limb that swings changes the model's box without the body moving.
// For each trace texel on the room's walls and floor the CPU knows its direct lamp light (every lamp it sees, 27 points of
// each lamp's block (a 3x3x3 lattice), each point blocked or not by the box): a frame changes it by the share c of the larger of its two values.
// Prints, over the moving frames: the texels a frame restarts (reactive mask 1) by their c (none, under 10%, 10% or more),
// the texels only shortened, and the texels whose c is 10% or more; on texels the box's shadow never reaches (c 0 at every frame,
// and at none of the texels within four of them, which the spatial filter mixes in) the frame-to-frame
// change of the filtered light and the share over 25% away from their settled light (specks); and on texels the shadow
// crosses, the filtered light's frame-to-frame change against the change of their direct light. GI_PW_SHADE=0 turns
// entityShade off. GI_PW_SPURIOUS=<share> fails the step when, of the texels restarted during the move, more than that
// share had no change of their own light (c 0); GI_PW_FLICKER=<ratio> fails it when the shadow-free texels' frame-to-frame
// change exceeds that ratio of the same texels' change while the box stood. GI_PW_MAP=<file> writes a PPM of the middle
// moving frame: red restarted, green changed by 10% or more, dim green crossed at some frame.
static uint8_t *playerReadR8(Enc *enc, id<MTLTexture> t) {
	int w = (int)t.width, h = (int)t.height, pitch = (w + 255) & ~255;
	id<MTLBuffer> b = [enc->ctx->device newBufferWithLength:(size_t)pitch * h options:MTLResourceStorageModeShared];
	id<MTLBlitCommandEncoder> c = [mc_frame_cmd(enc) blitCommandEncoder];
	[c copyFromTexture:t sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(w, h, 1)
	          toBuffer:b destinationOffset:0 destinationBytesPerRow:pitch destinationBytesPerImage:(size_t)pitch * h];
	[c endEncoding];
	finish(enc);
	uint8_t *v = malloc((size_t)w * h);
	for (int y = 0; y < h; y++) memcpy(v + (size_t)y * w, (uint8_t *)b.contents + (size_t)y * pitch, w);
	[b release];
	return v;
}
enum { PW_POINTS = 27, PW_MAX_LAMPS = 9 };
typedef struct {
	double point[3];
	int lamps;
	double weight[PW_MAX_LAMPS]; // facing over squared distance, 0 where the lamp is not seen
	int lamp[PW_MAX_LAMPS];
} PlayerWalkTexel;
static double playerWalkLight(const PlayerWalkTexel *t, const simd_float3 *lampCentres, simd_float3 lo, simd_float3 hi, bool box) {
	double sum = 0;
	for (int j = 0; j < t->lamps; j++) {
		int open = 0;
		simd_float3 c = lampCentres[t->lamp[j]];
		for (int k = 0; k < PW_POINTS; k++) {
			double to[3] = {c.x + .45 * (k % 3 - 1), c.y + .45 * (k / 3 % 3 - 1), c.z + .45 * (k / 9 - 1)};
			open += !box || !playerSegmentHitsBox(t->point, to, lo, hi);
		}
		sum += t->weight[j] * open / PW_POINTS;
	}
	return sum;
}
static void checkPlayerWalk(GiPixel *s, GiState *g, Enc *enc, id<MTLTexture> scene, id<MTLTexture> depth, GiPixelParams p,
                            GiCell *cells, GiParams *gp) {
	int n = gp->info[0], w = (int)scene.width, h = (int)scene.height;
	check(n == 32, "the walk fixture uses the 32-block scene");
	const char *mode = getenv("GI_PW_MODE") ? getenv("GI_PW_MODE") : "walk";
	const bool idle = !strcmp(mode, "idle");
	const int settle = getenv("GI_PW_SETTLE") ? atoi(getenv("GI_PW_SETTLE")) : 256;
	const int move = getenv("GI_PW_MOVE") ? atoi(getenv("GI_PW_MOVE")) : 96;
	const int hold = getenv("GI_PW_HOLD") ? atoi(getenv("GI_PW_HOLD")) : 48;
	const float speed = getenv("GI_PW_SPEED") ? (float)atof(getenv("GI_PW_SPEED")) : .07f;
	const float swing = getenv("GI_PW_SWING") ? (float)atof(getenv("GI_PW_SWING")) : .05f;
	const int lamps = getenv("GI_PW_LAMPS") ? atoi(getenv("GI_PW_LAMPS")) : 1;
	const int shade = getenv("GI_PW_SHADE") ? atoi(getenv("GI_PW_SHADE")) : 1;
	check(lamps >= 1 && lamps <= PW_MAX_LAMPS, "GI_PW_LAMPS from 1 to 9");
	mc_gipixel_entity_shade(s, shade);
	const uint8_t whiteSkin[4] = {255, 255, 255, 255};
	id<MTLTexture> white = playerTexture(enc->ctx->device, MTLPixelFormatRGBA8Unorm_sRGB, 1, 1, whiteSkin);
	WrPixel *ids = calloc((size_t)w * h, sizeof(WrPixel));
	simd_float4x4 proj = p.projection;
	p.grid = (simd_float4){-16.5f, -12, -24, n};
	p.settings = (simd_float4){1, 0, 2, 3};
	p.sun = p.sky = (simd_float4){0};
	p.lightDir = (simd_float4){0, 1, 0, 0};
	p.movers = (simd_uint4){0, 1, 0, 1};
	simd_float3 camera = {16.5f, 12, 24};
	simd_float4x4 view = wrPitch(10), viewProj = simd_mul(proj, view);
	p.view = view;
	p.invViewProj = simd_inverse(viewProj);
	p.prevViewProj = viewProj;
	memset(cells, 0, (size_t)n * n * n * sizeof(*cells));
	for (int zc = 0; zc < n; zc++)
		for (int y = 0; y < n; y++)
			for (int x = 0; x < n; x++) {
				GiCell *c = cells + giIndex(x, y, zc, n);
				if (!(y <= 7 || (zc == 4 && y < 21))) continue;
				c->albedo[0] = c->albedo[1] = c->albedo[2] = .6f;
				c->albedo[3] = 1;
			}
	simd_float3 centres[PW_MAX_LAMPS];
	int lampIndex[PW_MAX_LAMPS];
	for (int l = 0; l < lamps; l++) { // (GI_PLAYER_MOTION_ONLY's lamps)
		simd_int3 at = l < 2 ? (simd_int3){16 - 9 * l, 9, 14} : (simd_int3){4 + (l * 11) % 25, 9 + (l * 5) % 3, 25 + (l * 3) % 7};
		GiCell *lamp = cells + giIndex(at.x, at.y, at.z, n);
		lamp->albedo[0] = lamp->albedo[1] = lamp->albedo[2] = .5f;
		lamp->albedo[3] = 1;
		lamp->emission[0] = lamp->emission[1] = lamp->emission[2] = 8;
		centres[l] = (simd_float3){at.x + .5f, at.y + .5f, at.z + .5f};
		lampIndex[l] = (int)giIndex(at.x, at.y, at.z, n);
	}
	publish(g, cells, gp);
	GiPlayerDrawInput draw = {(uint64_t)(uintptr_t)white, 0, 6, .1f, 0};
	float *opaque = wrRaster(enc, s, scene, depth, cells, n, &p, viewProj, false, 1, false, ids);
	// The receivers: each trace texel's surface (walls and floor, not the lamps), its lamps and their weights.
	int sw = s->w, sh = s->h, count = sw * sh;
	PlayerWalkTexel *texels = calloc((size_t)count, sizeof(*texels));
	bool *receiver = calloc((size_t)count, 1);
	for (int ty = 0; ty < sh; ty++)
		for (int tx = 0; tx < sw; tx++) {
			int rx = (int)((tx + .5f) * w / sw), ry = (int)((ty + .5f) * h / sh), i = ty * sw + tx;
			float zz = opaque[ry * w + rx];
			WrPixel id = ids[ry * w + rx];
			if (zz <= 0 || id.cell < 0) continue;
			bool isLamp = false;
			for (int l = 0; l < lamps; l++) isLamp |= id.cell == lampIndex[l];
			if (isLamp) continue;
			float q[3];
			wrUnproject(&p, rx + .5f, ry + .5f, zz, q);
			double normal[3] = {0};
			normal[id.face / 2] = id.face & 1 ? -1 : 1;
			PlayerWalkTexel *t = texels + i;
			for (int k = 0; k < 3; k++) t->point[k] = q[k] - p.grid[k] + .01 * normal[k];
			for (int l = 0; l < lamps; l++) {
				double d[3], len = 0, facing = 0;
				for (int k = 0; k < 3; k++) {
					d[k] = centres[l][k] - t->point[k];
					len += d[k] * d[k];
				}
				len = sqrt(len);
				for (int k = 0; k < 3; k++) {
					d[k] /= len;
					facing += d[k] * normal[k];
				}
				if (facing <= 0) continue;
				int cell[3];
				double hitNormal[3], near;
				if (wrWalk(cells, n, t->point, d, len, cell, hitNormal, &near) < 0) continue;
				if ((int)giIndex(cell[0], cell[1], cell[2], n) != lampIndex[l]) continue;
				t->lamp[t->lamps] = l;
				t->weight[t->lamps++] = facing / (len * len);
			}
			receiver[i] = t->lamps > 0;
		}
	free(opaque);
	// The box at each frame: none in the first run; then the start, the move and the end.
	const int total = settle + move + hold;
	simd_float3 *los = calloc((size_t)total, sizeof(simd_float3)), *his = calloc((size_t)total, sizeof(simd_float3));
	for (int f = 0; f < total; f++) {
		int moved = f < settle ? 0 : f < settle + move ? f - settle + 1 : move;
		float x = idle ? 16.2f : 13.2f + speed * moved;
		los[f] = (simd_float3){x, 8, 9.85f};
		his[f] = (simd_float3){x + .6f, 9.8f, 10.15f};
		if (idle && f >= settle && f < settle + move && (f & 1)) his[f].x += swing;
	}
	// The direct lamp light of each receiver at each frame, without the box, and the share c each frame changes it by.
	float *light = calloc((size_t)count * total, sizeof(float));
	double *full = calloc((size_t)count, sizeof(double));
	bool *touched = calloc((size_t)count, 1);
	for (int i = 0; i < count; i++) {
		if (!receiver[i]) continue;
		full[i] = playerWalkLight(texels + i, centres, los[0], his[0], false);
		for (int f = 0; f < total; f++) light[(size_t)i * total + f] = (float)playerWalkLight(texels + i, centres, los[f], his[f], true);
		for (int f = settle; f < total; f++) touched[i] |= light[(size_t)i * total + f] != light[(size_t)i * total + f - 1];
	}
	// Shadow-free: no texel within PW_NEAR trace texels is crossed (the spatial filter mixes neighbours legitimately).
	enum { PW_NEAR = 4 };
	bool *quietTexel = calloc((size_t)count, 1);
	for (int i = 0; i < count; i++) {
		if (!receiver[i] || touched[i]) continue;
		bool clear = true;
		for (int dy = -PW_NEAR; dy <= PW_NEAR && clear; dy++)
			for (int dx = -PW_NEAR; dx <= PW_NEAR && clear; dx++) {
				int x = i % sw + dx, y = i / sw + dy;
				if (x >= 0 && y >= 0 && x < sw && y < sh) clear = !touched[y * sw + x];
			}
		quietTexel[i] = clear;
	}
	// The run without the box (its settled light per texel), then with it.
	double *settled = calloc((size_t)count, sizeof(double)), *standing = calloc((size_t)count, sizeof(double));
	double *before = calloc((size_t)count, sizeof(double));
	const int warm = 160, last = 32;
	PlayerVertex v[24];
	double crossObserved = 0, crossDirect = 0, standTick = 0, standTexels = 0;
	long resetSum[3] = {0}, partialSum[3] = {0}, changedSum = 0, frames = 0, quietTexelFrames = 0, quietSpecks = 0;
	double quietTick = 0;
	for (int f = -warm; f < total; f++) @autoreleasepool {
		free(wrRaster(enc, s, scene, depth, cells, n, &p, viewProj, false, 1, false, ids));
		mc_gipixel_actor_begin(s, 1);
		if (f >= 0) {
			playerLightBox(v, los[f], his[f], camera);
			check(mc_gipixel_player_set(s, v, 6, &draw, 1, 0) == 1, "model kept for the walk fixture");
		} else
			mc_gipixel_player_set(s, NULL, 0, NULL, 0, 0);
		mc_gipixel_player_look(s, f >= 0 ? 4 : 0);
		p.control = (simd_uint4){1, 2, 50000 + f + warm, f == -warm};
		check(mc_gipixel_resolve(s, g, enc, scene, depth, &p) == 3, "compute-filtered resolve for the walk fixture");
		id<MTLTexture> out = s->output;
		float *o = pixels(enc, out);
		uint8_t *reactive = f >= settle ? playerReadR8(enc, s->reactive) : NULL;
		int ow = (int)out.width, oh = (int)out.height;
		FILE *map = getenv("GI_PW_MAP") && f == settle + move / 2 ? fopen(getenv("GI_PW_MAP"), "wb") : NULL;
		if (map) fprintf(map, "P6 %d %d 255\n", sw, sh);
		for (int i = 0; i < count; i++) {
			if (map) {
				double a = receiver[i] ? light[(size_t)i * total + f - 1] : 0, b = receiver[i] ? light[(size_t)i * total + f] : 0;
				bool reset = reactive[i] >= 250, changed = fmax(a, b) > 0 && fabs(a - b) / fmax(a, b) >= .1;
				uint8_t rgb[3] = {(uint8_t)(reset ? 255 : 0), (uint8_t)(changed ? 255 : touched[i] ? 60 : 0), (uint8_t)(receiver[i] ? 40 : 0)};
				fwrite(rgb, 1, 3, map);
			}
			if (!receiver[i]) continue;
			int ox = (i % sw) * ow / sw, oy = (i / sw) * oh / sh;
			const float *t = o + 4 * (oy * ow + ox);
			double y = .2126 * t[0] + .7152 * t[1] + .0722 * t[2];
			if (f < 0 && f >= -last) settled[i] += y / last;
			if (f >= settle - last && f < settle) standing[i] += y / last;
			if (f >= settle - last - 1 && f < settle) { // (the standing box's own frame-to-frame change, shadow-free texels)
				if (f >= settle - last && quietTexel[i] && settled[i] > 1e-6) standTick += fabs(y - before[i]) / settled[i], standTexels++;
			}
			if (f >= settle) {
				double c0 = light[(size_t)i * total + f - 1], c1 = light[(size_t)i * total + f];
				double c = fmax(c0, c1) > 0 ? fabs(c1 - c0) / fmax(c0, c1) : 0;
				int bucket = c <= 0 ? 0 : c < .1 ? 1 : 2;
				if (f < settle + move) {
					if (reactive[i] >= 250) resetSum[bucket]++;
					else if (reactive[i] > 0) partialSum[bucket]++;
					if (c >= .1) changedSum++;
				}
				if (quietTexel[i] && settled[i] > 1e-6 && f < settle + move) {
					quietTick += fabs(y - before[i]) / settled[i];
					quietSpecks += fabs(y - standing[i]) > .25 * standing[i];
					quietTexelFrames++;
				}
				if (touched[i] && full[i] > 0 && settled[i] > 1e-6 && f < settle + move) {
					crossObserved += fabs(y - before[i]) / settled[i];
					crossDirect += fabs(c1 - c0) / full[i];
				}
			}
			before[i] = y;
		}
		if (map) fclose(map);
		if (f >= settle && f < settle + move) frames++;
		free(reactive);
		free(o);
	}
	int receivers = 0, crossed = 0;
	for (int i = 0; i < count; i++) receivers += receiver[i], crossed += receiver[i] && touched[i];
	double perFrame = frames ? 1.0 / frames : 0;
	printf("PLAYER_WALK %s, entity shade %d, %d lamp%s, speed %.3f, swing %.3f; receivers %d, crossed by the shadow %d\n", mode, shade,
	       lamps, lamps > 1 ? "s" : "", speed, swing, receivers, crossed);
	printf("PLAYER_WALK restarted texels a frame: %.1f (no change of their own light %.1f, under 10%% %.1f, 10%% or more %.1f); "
	       "texels whose light changed by 10%% or more %.1f\n",
	       (resetSum[0] + resetSum[1] + resetSum[2]) * perFrame, resetSum[0] * perFrame, resetSum[1] * perFrame, resetSum[2] * perFrame,
	       changedSum * perFrame);
	printf("PLAYER_WALK shortened, not restarted, a frame: no change %.1f, under 10%% %.1f, 10%% or more %.1f\n", partialSum[0] * perFrame,
	       partialSum[1] * perFrame, partialSum[2] * perFrame);
	double quiet = quietTexelFrames ? quietTick / quietTexelFrames : 0, still = standTexels ? standTick / standTexels : 0;
	printf("PLAYER_WALK shadow-free texels: frame-to-frame change %.5f while it moves, %.5f while it stood (ratio %.2f); specks %.5f\n",
	       quiet, still, still > 0 ? quiet / still : 0, quietTexelFrames ? (double)quietSpecks / quietTexelFrames : 0);
	printf("PLAYER_WALK crossed texels: filtered frame-to-frame change %.4f a texel-frame against the direct light's %.4f (ratio %.2f)\n",
	       crossed && frames ? crossObserved / (crossed * frames) : 0, crossed && frames ? crossDirect / (crossed * frames) : 0,
	       crossDirect > 0 ? crossObserved / crossDirect : 0);
	long resets = resetSum[0] + resetSum[1] + resetSum[2];
	if (getenv("GI_PW_SPURIOUS")) {
		double share = resets ? (double)resetSum[0] / resets : 0, bound = atof(getenv("GI_PW_SPURIOUS"));
		printf("PLAYER_WALK restarts without a change of the texel's own light: %.3f of %ld (bound %.3f)\n", share, resets, bound);
		check(share <= bound, "a moving entity restarts only receivers whose light it changes (GI_PW_SPURIOUS)");
	}
	if (getenv("GI_PW_FLICKER")) {
		double bound = atof(getenv("GI_PW_FLICKER"));
		check(still > 0 && quiet / still <= bound, "a moving entity adds no flicker where its shadow does not fall (GI_PW_FLICKER)");
	}
	printf("PASS the walk fixture\n");
	fflush(stdout);
	free(los);
	free(his);
	free(light);
	free(full);
	free(touched);
	free(quietTexel);
	free(settled);
	free(standing);
	free(before);
	free(texels);
	free(receiver);
	mc_gipixel_player_look(s, 0);
	mc_gipixel_actor_begin(s, 0);
	mc_gipixel_player_set(s, NULL, 0, NULL, 0, 0);
	mc_gipixel_entity_shade(s, 0);
	[white release];
	free(ids);
}
