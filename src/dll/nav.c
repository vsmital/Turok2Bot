#include "engine.h"
#include <malloc.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

typedef void (*pf_fn)(void *);
typedef char (*pf_find_fn)(void *, void *, const float *, void *, uint32_t);
typedef void *(*find_region_fn)(void *, void *, const float *);

/* The engine takes the floor closest below the point; a point resting on a floor can round to just under it. */
static void *find_region(const float pos[3])
{
	void *world = T2B_VA(RVA_WORLD);
	float p[3] = {pos[0], pos[1], pos[2] + 8.0f};

	return ((find_region_fn)VSLOT(world, WORLD_FIND_REGION * 8))(world, NULL, p);
}

static int region_index(const void *r)
{
	uintptr_t base = *(uintptr_t *)T2B_VA(RVA_REGIONS);

	return r ? (int)(((uintptr_t)r - base) / REGION_SIZE) : -1;
}

int t2b_nav_region(const float pos[3])
{
	return region_index(find_region(pos));
}

static int g_last_next = -1;
static int g_blocked; /* last route rises across a wall that is neither Climb nor Ladder */
static int g_dump, g_dumped; /* T2B_NAV_DUMP=1: log the first routes searched */

int t2b_nav_last_next(void)
{
	return g_last_next;
}

int t2b_nav_last_blocked(void)
{
	return g_blocked;
}

static uint32_t region_flags(const uint8_t *r)
{
	const uint8_t *set = *(uint8_t *const *)(r + 0x18);

	return *(const uint16_t *)(r + 0x20) | (set ? *(const uint32_t *)set : 0);
}

static float centre_z(const uint8_t *r)
{
	return ((*(float *const *)(r + 0x28))[2] + (*(float *const *)(r + 0x30))[2] + (*(float *const *)(r + 0x38))[2]) /
	       3.0f;
}

/* The search never compares floor heights, so a route can go up any wall (ai.md, Crossing test).
 * Walk it start to goal: a rise of more than a step between floor regions must cross a Climb or
 * Ladder wall, or a walker cannot take it. */
static void check_route(const uint8_t *pf)
{
	const uint8_t *link = *(uint8_t *const *)(pf + PF_START_LINK), *prev = NULL;
	uint32_t walls = 0; /* flags of the wall regions since the last floor */

	if (g_dump == 0) {
		char v[4];

		g_dump = GetEnvironmentVariableA("T2B_NAV_DUMP", v, sizeof v) && v[0] == '1' ? 1 : -1;
	}
	g_blocked = 0;
	for (int i = 0; link && i < 200; i++, link = *(uint8_t *const *)(link + 8)) {
		const uint8_t *r = *(uint8_t *const *)link;

		if (!r)
			continue;
		if (g_dump > 0 && g_dumped < 6)
			t2b_log("  link %d: region %d flags %08x z %.0f", i, region_index(r), region_flags(r), centre_z(r));
		if (region_flags(r) & REGION_WALL) {
			walls |= region_flags(r);
			continue;
		}
		if (prev && walls && centre_z(r) - centre_z(prev) > MAX_STEP && !(walls & (REGION_CLIMB | REGION_LADDER))) {
			if (!g_blocked && g_dump > 0)
				t2b_log("  route rises %.0f from region %d to %d over walls %08x", centre_z(r) - centre_z(prev),
				        region_index(prev), region_index(r), walls);
			g_blocked = 1;
		}
		prev = r;
		walls = 0;
	}
	if (g_dump > 0 && g_dumped < 6)
		t2b_log("  route %d: blocked %d", g_dumped++, g_blocked);
}

/* One region for the log: index, region flags, set flags, centroid. */
void t2b_nav_describe(int idx, char *buf, size_t n)
{
	uint8_t *regions = *(uint8_t **)T2B_VA(RVA_REGIONS), *r, *set;
	float *v[3], c[3];

	if (idx < 0 || !regions || idx >= *(int *)T2B_VA(RVA_REGION_COUNT)) {
		_snprintf_s(buf, n, _TRUNCATE, "region %d", idx);
		return;
	}
	r = regions + (size_t)idx * REGION_SIZE;
	set = *(uint8_t **)(r + 0x18);
	for (int i = 0; i < 3; i++)
		v[i] = *(float **)(r + 0x28 + 8 * i);
	for (int k = 0; k < 3; k++)
		c[k] = (v[0][k] + v[1][k] + v[2][k]) / 3.0f;
	_snprintf_s(buf, n, _TRUNCATE,
	            "region %d flags %04x set %08x/%04x/%04x z %.0f/%.0f/%.0f centre (%.0f %.0f %.0f)", idx,
	            *(uint16_t *)(r + 0x20), set ? *(uint32_t *)set : 0, set ? *(uint16_t *)(set + 4) : 0,
	            set ? *(uint16_t *)(set + 6) : 0, v[0][2], v[1][2], v[2][2], c[0], c[1], c[2]);
}

/* One search with a pathfinder of our own; out gets the next point toward goal. */
int t2b_nav_find(uint8_t *puppet, const float goal[3], uint32_t clip, float out[3], int *from, int *to)
{
	uint8_t *pf = _aligned_malloc(PF_SIZE, 16);
	uint8_t *wc = *(uint8_t **)(puppet + 0x188);
	void *goal_region;
	int ok = 0;

	if (!pf)
		return 0;
	memset(pf, 0, PF_SIZE);
	*from = wc ? region_index(*(void **)(wc + 0x68)) : -1;
	__try {
		goal_region = find_region(goal);
		*to = region_index(goal_region);
		((pf_fn)T2B_VA(RVA_PF_CTOR))(pf);
		ok = ((pf_find_fn)T2B_VA(RVA_PF_FIND))(pf, puppet, goal, goal_region, clip) != 0;
		if (ok) {
			memcpy(out, pf + PF_RESULT, 3 * sizeof(float));
			g_last_next = region_index(*(void **)(pf + PF_RESULT_REGION));
			check_route(pf);
		}
		((pf_fn)T2B_VA(RVA_PF_DTOR))(pf);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		t2b_log("nav: fault %08lx in a path search", GetExceptionCode());
		ok = -1;
	}
	_aligned_free(pf);
	return ok;
}

/* bot route: the first bot's route to the host, with both candidate clip flags. */
void t2b_nav_route_cmd(void)
{
	uint8_t *host = *(uint8_t **)(t2b_player(0) + PL_PUPPET);

	for (int id = 1; id < MAX_PLAYERS; id++) {
		uint8_t *p = t2b_player(id), *pup = *(uint8_t **)(p + PL_PUPPET), *mc;
		uint32_t clips[2];

		if (!*(uint8_t *)(p + PL_PRESENT) || !pup || !host || *(int *)(p + PL_STATE) != 3)
			continue;
		mc = *(uint8_t **)(pup + ACT_MOVEMENT);
		clips[0] = mc ? *(uint32_t *)(mc + MOVE_CLIP) : 0;
		clips[1] = CF_CHARACTER;
		for (int i = 0; i < 2; i++) {
			float out[3] = {0};
			int from = -1, to = -1;
			int ok = t2b_nav_find(pup, (float *)(host + ACT_ORIGIN), clips[i], out, &from, &to);

			t2b_print("bot %d clip %08x: region %d -> %d: %s (%.0f %.0f %.0f)", id, clips[i], from,
			          to, ok > 0 ? "next" : ok < 0 ? "FAULT" : "no route", out[0], out[1], out[2]);
			t2b_log("route: bot %d at (%.0f %.0f %.0f) clip %08x region %d -> %d ok %d next (%.0f %.0f %.0f)",
			        id, *(float *)(pup + ACT_ORIGIN), *(float *)(pup + ACT_ORIGIN + 4),
			        *(float *)(pup + ACT_ORIGIN + 8), clips[i], from, to, ok, out[0], out[1], out[2]);
		}
		/* To check against the outline showregioninfo (with showcollision) draws around the host. */
		{
			uint8_t *wc = *(uint8_t **)(host + 0x188), *r;
			int hr = t2b_nav_region((float *)(host + ACT_ORIGIN));
			float *v[3];

			if (hr >= 0) {
				r = *(uint8_t **)T2B_VA(RVA_REGIONS) + (size_t)hr * REGION_SIZE;
				for (int i = 0; i < 3; i++)
					v[i] = *(float **)(r + 0x28 + 8 * i);
				t2b_print("host at (%.0f %.0f %.0f): region %d (engine %d), corners (%.0f %.0f %.0f) (%.0f %.0f %.0f) (%.0f %.0f %.0f)",
				          *(float *)(host + ACT_ORIGIN), *(float *)(host + ACT_ORIGIN + 4), *(float *)(host + ACT_ORIGIN + 8), hr,
				          wc ? region_index(*(void **)(wc + 0x68)) : -1, v[0][0], v[0][1], v[0][2], v[1][0], v[1][1], v[1][2],
				          v[2][0], v[2][1], v[2][2]);
			}
		}
		return;
	}
	t2b_print("bot route: no spawned bot");
}

/* T2B_NAV_PROBE=N: one search per tic to each of the N regions nearest the bot by neighbour
 * steps, logging which ones have a route; shows the edge a route cannot cross. */
static int g_probe_max = -1, g_probe_n, g_probe_i, g_probe_order[4096];

static void probe_flood(int start)
{
	uint8_t *regions = *(uint8_t **)T2B_VA(RVA_REGIONS);
	int count = *(int *)T2B_VA(RVA_REGION_COUNT), head = 0;
	static uint8_t seen[65536];

	memset(seen, 0, sizeof seen);
	g_probe_n = 0;
	if (start < 0 || start >= count || count > (int)sizeof seen)
		return;
	g_probe_order[g_probe_n++] = start;
	seen[start] = 1;
	while (head < g_probe_n && g_probe_n < g_probe_max) {
		uint8_t *r = regions + (size_t)g_probe_order[head++] * REGION_SIZE;

		for (int e = 0; e < 3 && g_probe_n < g_probe_max; e++) {
			int nb = region_index(*(void **)(r + 0xb8 + 8 * e));

			if (nb >= 0 && nb < count && !seen[nb]) {
				seen[nb] = 1;
				g_probe_order[g_probe_n++] = nb;
			}
		}
	}
}

int t2b_nav_probe(uint8_t *puppet, uint32_t clip)
{
	uint8_t *regions = *(uint8_t **)T2B_VA(RVA_REGIONS), *r, *wc = *(uint8_t **)(puppet + 0x188);
	char v[16], desc[256];
	float c[3], out[3];
	int from, to, ok, nb[3];

	if (g_probe_max < 0) {
		g_probe_max = GetEnvironmentVariableA("T2B_NAV_PROBE", v, sizeof v) ? atoi(v) : 0;
		if (g_probe_max > 4096)
			g_probe_max = 4096;
		g_probe_i = -1;
	}
	if (!g_probe_max || !regions || !wc)
		return 0;
	if (g_probe_i < 0) {
		probe_flood(region_index(*(void **)(wc + 0x68)));
		t2b_log("probe: %d regions from region %d, clip %08x", g_probe_n, g_probe_n ? g_probe_order[0] : -1, clip);
		g_probe_i = 0;
	}
	if (g_probe_i >= g_probe_n)
		return 0;
	r = regions + (size_t)g_probe_order[g_probe_i] * REGION_SIZE;
	for (int k = 0; k < 3; k++)
		c[k] = ((*(float **)(r + 0x28))[k] + (*(float **)(r + 0x30))[k] + (*(float **)(r + 0x38))[k]) / 3.0f;
	for (int e = 0; e < 3; e++)
		nb[e] = region_index(*(void **)(r + 0xb8 + 8 * e));
	ok = t2b_nav_find(puppet, c, clip, out, &from, &to);
	t2b_nav_describe(g_probe_order[g_probe_i], desc, sizeof desc);
	t2b_log("probe %d: %s nbrs %d %d %d -> %s", g_probe_i, desc, nb[0], nb[1], nb[2],
	        ok > 0 ? (g_blocked ? "route, climbs a wall" : "route") : ok < 0 ? "FAULT" : "no route");
	g_probe_i++;
	return 1;
}

/* Our own route search over the region graph. FindPath gives up after 200 regions
 * (PATH_FIND_MAX_LINKS), short of most goals on finely meshed maps (ai.md, Runs, Harbor-9). */
#define PLAN_MAX 65536

static uint8_t *region_at(int i)
{
	return *(uint8_t **)T2B_VA(RVA_REGIONS) + (size_t)i * REGION_SIZE;
}

static const float *vert(const uint8_t *r, int k)
{
	return *(const float *const *)(r + 0x28 + 8 * k);
}

static void centroid(const uint8_t *r, float c[3])
{
	for (int k = 0; k < 3; k++)
		c[k] = (vert(r, 0)[k] + vert(r, 1)[k] + vert(r, 2)[k]) / 3.0f;
}

static float min_z(const uint8_t *r)
{
	return fminf(vert(r, 0)[2], fminf(vert(r, 1)[2], vert(r, 2)[2]));
}

static float max_z(const uint8_t *r)
{
	return fmaxf(vert(r, 0)[2], fmaxf(vert(r, 1)[2], vert(r, 2)[2]));
}

/* Wall flag, or a floor steeper than the engine's slope limit (normal z <= 0.5). */
static int steep(const uint8_t *r)
{
	const float *a = vert(r, 0), *b = vert(r, 1), *c = vert(r, 2);
	float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
	float vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
	float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
	float len = sqrtf(nx * nx + ny * ny + nz * nz);

	return (*(const uint16_t *)(r + 0x20) & REGION_WALL) || len <= 0.0f || fabsf(nz) / len <= 0.5f;
}

/* Floor height of r's plane at (x, y). */
static float floor_at(const uint8_t *r, float x, float y)
{
	const float *a = vert(r, 0), *b = vert(r, 1), *c = vert(r, 2);
	float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
	float vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
	float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;

	return a[2] - (nx * (x - a[0]) + ny * (y - a[1])) / nz;
}

static int climbable(const uint8_t *r)
{
	return (region_flags(r) & (REGION_CLIMB | REGION_LADDER)) != 0;
}

static const char *g_why; /* why can_step last refused */
static float g_rise;

/* Can a walker go from a into its neighbour b across a's edge e? 0 no, 1 walking, 2 with a jump. */
static int can_step(const uint8_t *a, int e, const uint8_t *b)
{
	uint32_t fb = region_flags(b);
	const uint8_t *set = *(uint8_t *const *)(b + 0x18);
	float ca[3], cb[3], mx, my, rise;
	int back = 0;

	for (int i = 0; i < 3; i++)
		back |= *(const uint8_t *const *)(b + 0xb8 + 8 * i) == a;
	g_why = !back ? "one-way" : "flags";
	if (!back || (fb & 6) == 2 || (fb & (0x80 | 0x100 | 0x4000 | 0x80000 | 0x400000)) || (set && (*(const uint16_t *)(set + 6) & 2)))
		return 0;
	if (climbable(a) || climbable(b))
		return 1;
	centroid(a, ca);
	centroid(b, cb);
	if (steep(b)) {
		if (cb[2] <= ca[2])
			return 1;
		rise = max_z(b) - (steep(a) ? min_z(a) : ca[2]);
	} else {
		mx = (vert(a, (e + 2) % 3)[0] + vert(a, e)[0]) / 2.0f;
		my = (vert(a, (e + 2) % 3)[1] + vert(a, e)[1]) / 2.0f;
		/* Off a wall one lands at its foot. */
		rise = floor_at(b, mx, my) - (steep(a) ? min_z(a) : floor_at(a, mx, my));
		/* No point of b lies higher than its top vertex, none of a lower than its bottom one. */
		rise = fminf(rise, max_z(b) - min_z(a));
	}
	g_why = "too high";
	g_rise = rise;
	return rise <= MAX_STEP ? 1 : rise <= JUMP_STEP ? 2 : 0;
}

/* Fills the midpoint of the edge from region ia into ib and returns 1 when that step is a jump. */
int t2b_nav_jump_edge(int ia, int ib, float mid[3])
{
	uint8_t *a = region_at(ia), *b = region_at(ib);

	for (int e = 0; e < 3; e++)
		if (*(uint8_t **)(a + 0xb8 + 8 * e) == b) {
			for (int k = 0; k < 3; k++)
				mid[k] = (vert(a, (e + 2) % 3)[k] + vert(a, e)[k]) / 2.0f;
			return can_step(a, e, b) == 2;
		}
	return 0;
}

/* Teleporters and jump pads: from the region sets at load, and learned by the bots. */
#define TELE_MAX 1024
static int g_tele_src[TELE_MAX], g_tele_dst[TELE_MAX], g_teles;
static float g_tele_pos[TELE_MAX][3]; /* where it fired */
static uint8_t g_is_tele[PLAN_MAX], g_deadly[PLAN_MAX]; /* deadly: a bot died going through it */
static int g_tele_of[PLAN_MAX]; /* a teleporter region's entry in g_tele_* */
static void *g_tele_level; /* region array they belong to */

/* Plan nodes: a region by its index, and a teleporter region a player arrived in by teleport (which
 * does not send them on) as count + its entry. */
#define NODE_MAX (PLAN_MAX + TELE_MAX)
static float g_cost[NODE_MAX], g_key[3 * NODE_MAX];
static int g_prev[NODE_MAX], g_heap[3 * NODE_MAX];
static unsigned g_seen[NODE_MAX], g_closed[NODE_MAX], g_gen;

static void heap_push(int *n, int r, float key)
{
	int i = (*n)++;

	while (i > 0 && g_key[(i - 1) / 2] > key) {
		g_heap[i] = g_heap[(i - 1) / 2];
		g_key[i] = g_key[(i - 1) / 2];
		i = (i - 1) / 2;
	}
	g_heap[i] = r;
	g_key[i] = key;
}

static int heap_pop(int *n)
{
	int top = g_heap[0], i = 0, last = --(*n);
	float key = g_key[last];

	for (;;) {
		int c = 2 * i + 1;

		if (c >= last)
			break;
		if (c + 1 < last && g_key[c + 1] < g_key[c])
			c++;
		if (g_key[c] >= key)
			break;
		g_heap[i] = g_heap[c];
		g_key[i] = g_key[c];
		i = c;
	}
	g_heap[i] = g_heap[last];
	g_key[i] = key;
	return top;
}

static int g_safe_dirty = 1, g_scan_pending;

#define BLOCK_MAX 64
static int g_block[BLOCK_MAX][2], g_blocks; /* crossings a bot was turned back from, either way */

static int edge_blocked(int a, int b)
{
	for (int i = 0; i < g_blocks; i++)
		if ((g_block[i][0] == a && g_block[i][1] == b) || (g_block[i][0] == b && g_block[i][1] == a))
			return 1;
	return 0;
}

static void tele_check_level(void)
{
	if (g_tele_level != *(void **)T2B_VA(RVA_REGIONS)) {
		memset(g_is_tele, 0, sizeof g_is_tele);
		memset(g_deadly, 0, sizeof g_deadly);
		g_teles = 0;
		g_blocks = 0;
		g_tele_level = *(void **)T2B_VA(RVA_REGIONS);
		g_safe_dirty = 1;
		g_scan_pending = 1;
	}
}

static int node_region(int u, int count)
{
	return u < count ? u : g_tele_src[u - count];
}

/* The node a teleport into region r arrives at. */
static int landing(int r, int count)
{
	return g_is_tele[r] ? count + g_tele_of[r] : r;
}

static int same_set(int a, int b)
{
	void *sa = *(void **)(region_at(a) + 0x18);

	return sa && sa == *(void **)(region_at(b) + 0x18);
}

/* Where walking from node u into region nb leads: a teleporter fires only on entering its set. */
static int walk_into(int u, int nb, int count)
{
	return u >= count && g_is_tele[nb] && same_set(g_tele_src[u - count], nb) ? landing(nb, count) : nb;
}

int t2b_nav_same_set(int a, int b)
{
	int count = *(int *)T2B_VA(RVA_REGION_COUNT);

	return a >= 0 && b >= 0 && a < count && b < count && same_set(a, b);
}

/* The node a walker reaches from node u along its e-th way on (e < 3), or -1. */
static int edge_to(int u, int e, int count)
{
	uint8_t *a, *b;
	int nb;

	if (u < count && g_is_tele[u])
		return e == 0 ? landing(g_tele_dst[g_tele_of[u]], count) : -1;
	a = region_at(node_region(u, count));
	b = *(uint8_t **)(a + 0xb8 + 8 * e);
	nb = region_index(b);
	return b && nb >= 0 && nb < count && !g_deadly[nb] && can_step(a, e, b) ? walk_into(u, nb, count) : -1;
}

/* The j-th node a walker reaches node v from (j < 3 + g_teles), or -1. */
static int edge_from(int v, int j, int count)
{
	if (v >= count) {
		int d = g_tele_src[v - count];

		if (j < 3) {
			int na = region_index(*(uint8_t **)(region_at(d) + 0xb8 + 8 * j));

			if (na < 0 || na >= count || !g_is_tele[na])
				return -1;
			na = landing(na, count);
			for (int e = 0; e < 3; e++)
				if (edge_to(na, e, count) == v)
					return na;
			return -1;
		}
		return j - 3 < g_teles && g_tele_dst[j - 3] == d ? g_tele_src[j - 3] : -1;
	}
	if (j < 3) {
		uint8_t *a = *(uint8_t **)(region_at(v) + 0xb8 + 8 * j);
		int na = region_index(a);

		if (!a || na < 0 || na >= count)
			return -1;
		na = landing(na, count);
		for (int e = 0; e < 3; e++)
			if (edge_to(na, e, count) == v)
				return na;
		return -1;
	}
	j -= 3;
	return j < g_teles && !g_is_tele[v] && g_tele_dst[j] == v ? g_tele_src[j] : -1;
}

/* safe: the region leads back to the map's largest strongly connected part. A route never leaves the
 * safe regions, so a drop into an area with no way out is no route. */
static uint8_t g_safe[NODE_MAX];
static int g_comp[NODE_MAX], g_order[NODE_MAX], g_stk[NODE_MAX], g_stk_e[NODE_MAX];

static void compute_safe(int count)
{
	int norder = 0, best = -1, best_size = 0, ncomp = 0, unsafe = 0, nodes = count + g_teles;

	memset(g_comp, 0xff, sizeof(int) * nodes);
	memset(g_safe, 0, (size_t)nodes);
	/* Kosaraju: finish order forward, then components backward. g_safe marks visited in the first pass. */
	for (int s = 0; s < nodes; s++) {
		int sp = 0;

		if (g_safe[s])
			continue;
		g_safe[s] = 1;
		g_stk[sp] = s, g_stk_e[sp++] = 0;
		while (sp) {
			int r = g_stk[sp - 1], e = g_stk_e[sp - 1]++, nb;

			if (e >= 3) {
				g_order[norder++] = r;
				sp--;
				continue;
			}
			if ((nb = edge_to(r, e, count)) >= 0 && !g_safe[nb]) {
				g_safe[nb] = 1;
				g_stk[sp] = nb, g_stk_e[sp++] = 0;
			}
		}
	}
	for (int i = norder - 1; i >= 0; i--) {
		int s = g_order[i], sp = 0, size = 0;

		if (g_comp[s] >= 0)
			continue;
		g_comp[s] = ncomp;
		g_stk[sp++] = s;
		while (sp) {
			int r = g_stk[--sp];

			size++;
			for (int j = 0; j < 3 + g_teles; j++) {
				int na = edge_from(r, j, count);

				if (na >= 0 && g_comp[na] < 0) {
					g_comp[na] = ncomp;
					g_stk[sp++] = na;
				}
			}
		}
		if (size > best_size)
			best_size = size, best = ncomp;
		ncomp++;
	}
	memset(g_safe, 0, (size_t)nodes);
	{
		int sp = 0;

		for (int r = 0; r < nodes; r++)
			if (g_comp[r] == best)
				g_safe[r] = 1, g_stk[sp++] = r;
		while (sp) {
			int r = g_stk[--sp];

			for (int j = 0; j < 3 + g_teles; j++) {
				int na = edge_from(r, j, count);

				if (na >= 0 && !g_safe[na]) {
					g_safe[na] = 1;
					g_stk[sp++] = na;
				}
			}
		}
	}
	for (int r = 0; r < count; r++)
		unsafe += !g_safe[r];
	g_safe_dirty = 0;
	t2b_log("nav: main area %d of %d regions; %d cannot get back to it", best_size, count, unsafe);
}

static void add_teleporter(int src, int dst, const float pos[3])
{
	if (src < 0 || src >= PLAN_MAX || dst < 0 || g_teles >= TELE_MAX)
		return;
	for (int i = 0; i < g_teles; i++)
		if (g_tele_src[i] == src)
			return;
	memcpy(g_tele_pos[g_teles], pos, sizeof g_tele_pos[0]);
	g_tele_of[src] = g_teles;
	g_tele_src[g_teles] = src;
	g_tele_dst[g_teles++] = dst;
	g_is_tele[src] = 1;
	g_safe_dirty = 1;
}

/* At pos in region src a player was sent to region dst. */
void t2b_nav_teleporter(int src, int dst, const float pos[3])
{
	tele_check_level();
	/* The player's region lags a tic: a known teleporter next to src that sends to dst fired. */
	if (src >= 0 && src < PLAN_MAX && !g_is_tele[src])
		for (int e = 0; e < 3; e++) {
			int nb = region_index(*(uint8_t **)(region_at(src) + 0xb8 + 8 * e));

			if (nb >= 0 && nb < PLAN_MAX && g_is_tele[nb] && g_tele_dst[g_tele_of[nb]] == dst)
				return;
		}
	add_teleporter(src, dst, pos);
}

/* The region of the warp point a local teleporter with this id sends a player to, or -1. */
static int warp_point(int id)
{
	uint8_t *head = T2B_VA(RVA_OBJECT_LIST), *node;

	for (node = *(uint8_t **)head; node && node != head; node = *(uint8_t **)node) {
		uint8_t *o = *(uint8_t **)(node + 0x10), *wc;

		if (o && *(uintptr_t *)o == (uintptr_t)T2B_VA(RVA_VT_ACTOR) && !o[OBJ_REMOVED] &&
		    *(int *)(o + ACT_TYPE) == ACT_TYPE_WARP_POINT && *(int *)(o + ACT_TID) == id && (wc = *(uint8_t **)(o + ACT_WORLD)))
			return region_index(*(void **)(wc + WC_REGION));
	}
	return -1;
}

/* Every region of a local teleporter's set sends a player to its warp point; a jump pad's to its target. */
static void scan_teleporters(int count)
{
	int teles = 0, pads = 0, missing = 0;

	g_scan_pending = 0;
	for (int i = 0; i < count; i++) {
		uint8_t *set = *(uint8_t **)(region_at(i) + 0x18);
		float c[3];
		int dst;

		if (!set)
			continue;
		centroid(region_at(i), c);
		if ((*(uint32_t *)set & SET_TELEPORT) && (*(uint16_t *)(set + 6) & SET6_LOCAL_TELEPORT)) {
			if ((dst = warp_point(*(int16_t *)(set + SET_WARP_ID))) < 0)
				missing++;
			else
				add_teleporter(i, dst, c), teles++;
		} else if (*(uint16_t *)(set + 4) & SET4_JUMPPAD) {
			if ((dst = t2b_nav_region((float *)(set + SET_JUMP_TARGET))) >= 0)
				add_teleporter(i, dst, c), pads++;
		} else
			continue;
		if (g_is_tele[i]) {
			float d[3];

			centroid(region_at(g_tele_dst[g_teles - 1]), d);
			t2b_log("nav: %s region %d set %p (%.0f %.0f %.0f) -> region %d (%.0f %.0f %.0f)", *(uint16_t *)(set + 4) & SET4_JUMPPAD ? "jump pad" : "teleporter",
			        i, (void *)set, c[0], c[1], c[2], g_tele_dst[g_teles - 1], d[0], d[1], d[2]);
		}
	}
	t2b_log("nav: %d teleporter regions, %d jump pad regions, %d teleporter regions without a warp point", teles, pads, missing);
}

void t2b_nav_deadly(int idx)
{
	tele_check_level();
	if (idx >= 0 && idx < PLAN_MAX && !g_deadly[idx])
		g_deadly[idx] = 1, g_safe_dirty = 1;
}

void t2b_nav_block(int a, int b)
{
	tele_check_level();
	if (g_blocks < BLOCK_MAX && !edge_blocked(a, b))
		g_block[g_blocks][0] = a, g_block[g_blocks][1] = b, g_blocks++;
}

int t2b_nav_safe(int idx)
{
	return idx >= 0 && idx < PLAN_MAX && g_safe[idx];
}

static int contains_xy(const uint8_t *r, float x, float y)
{
	int pos = 0, neg = 0;

	for (int k = 0; k < 3; k++) {
		const float *a = vert(r, k), *b = vert(r, (k + 1) % 3);
		float c = (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]);

		pos |= c > 0.0f;
		neg |= c < 0.0f;
	}
	return !(pos && neg);
}

/* Can a bot in region `from` at pos move to (x, y) without leaving walkable ground: through at most
 * two walkable steps, no hazard, no learned death spot, and no drop of more than MAX_STEP? */
int t2b_nav_safe_step(int from, const float pos[3], float x, float y)
{
	uint8_t *a, *b, *c;
	float z0;

	if (from < 0 || from >= *(int *)T2B_VA(RVA_REGION_COUNT) || from >= PLAN_MAX)
		return 0;
	__try {
		a = region_at(from);
		z0 = steep(a) ? pos[2] : floor_at(a, pos[0], pos[1]);
		/* A wall region also spans the drop below its top edge: on one, only its floor neighbours count. */
		if (!steep(a) && contains_xy(a, x, y))
			return 1;
		for (int i = 0; i < 3; i++) {
			if (!(b = *(uint8_t **)(a + 0xb8 + 8 * i)) || g_deadly[region_index(b)] || can_step(a, i, b) != 1 || steep(b) ||
			    (g_safe[from] && !g_safe[region_index(b)]))
				continue;
			if (contains_xy(b, x, y))
				return floor_at(b, x, y) > z0 - MAX_STEP;
			for (int j = 0; j < 3; j++) {
				if (!(c = *(uint8_t **)(b + 0xb8 + 8 * j)) || c == a || g_deadly[region_index(c)] ||
				    can_step(b, j, c) != 1 || steep(c) || (g_safe[from] && !g_safe[region_index(c)]))
					continue;
				if (contains_xy(c, x, y))
					return floor_at(c, x, y) > z0 - MAX_STEP;
			}
		}
	} __except (1) {
	}
	return 0;
}

/* The point of the edge from region a into neighbour b nearest to `from`, kept 24 units off the edge's ends. */
int t2b_nav_portal(int a, int b, const float from[3], float out[3])
{
	int count = *(int *)T2B_VA(RVA_REGION_COUNT);
	uint8_t *ra, *rb;

	if (a < 0 || b < 0 || a >= count || b >= count)
		return 0;
	ra = region_at(a), rb = region_at(b);
	for (int e = 0; e < 3; e++) {
		const float *p, *q;
		float dx, dy, len, t, m;

		if (*(uint8_t **)(ra + 0xb8 + 8 * e) != rb)
			continue;
		p = vert(ra, (e + 2) % 3), q = vert(ra, e);
		dx = q[0] - p[0], dy = q[1] - p[1], len = sqrtf(dx * dx + dy * dy);
		if (len < 1.0f)
			return 0;
		m = len > 48.0f ? 24.0f / len : 0.5f;
		t = ((from[0] - p[0]) * dx + (from[1] - p[1]) * dy) / (len * len);
		t = t < m ? m : t > 1.0f - m ? 1.0f - m : t;
		out[0] = p[0] + t * dx, out[1] = p[1] + t * dy;
		out[2] = p[2] + t * (q[2] - p[2]);
		return 1;
	}
	return 0;
}

/* Whether the floor under (x, y) lies more than a step below z. */
int t2b_nav_drop(float x, float y, float z)
{
	float q[3] = {x, y, z};
	uint8_t *r = find_region(q);

	return !r || floor_at(r, x, y) < z - MAX_STEP;
}

int t2b_nav_contains(int idx, float x, float y)
{
	return idx >= 0 && idx < *(int *)T2B_VA(RVA_REGION_COUNT) && contains_xy(region_at(idx), x, y);
}

/* The point a teleporter in region idx fired at, if it is one. */
int t2b_nav_tele_point(int idx, float out[3])
{
	tele_check_level();
	for (int i = 0; i < g_teles; i++)
		if (g_tele_src[i] == idx) {
			memcpy(out, g_tele_pos[i], sizeof g_tele_pos[0]);
			return 1;
		}
	return 0;
}

int t2b_nav_steep(int idx)
{
	return steep(region_at(idx));
}

/* A climbable wall: its centroid and horizontal unit normal (either side). */
int t2b_nav_climb_wall(int idx, float c[3], float n[2])
{
	const uint8_t *r;
	const float *a, *b, *d;
	float ux, uy, uz, vx, vy, vz, nx, ny, len;

	if (idx < 0 || idx >= *(int *)T2B_VA(RVA_REGION_COUNT))
		return 0;
	r = region_at(idx);
	if (!climbable(r) || !steep(r))
		return 0;
	a = vert(r, 0), b = vert(r, 1), d = vert(r, 2);
	ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
	vx = d[0] - a[0], vy = d[1] - a[1], vz = d[2] - a[2];
	nx = uy * vz - uz * vy, ny = uz * vx - ux * vz;
	len = sqrtf(nx * nx + ny * ny);
	if (len <= 0.0f)
		return 0;
	n[0] = nx / len, n[1] = ny / len;
	centroid(r, c);
	return 1;
}

/* A* from region `from` to region `to`; fills path (from .. to) and returns its length, 0 if none.
 * landed: the player arrived in `from` by teleport. With `to` < 0 it floods instead and returns how many
 * nodes are reachable. */
int t2b_nav_plan(int from, int landed, int to, int *path, int max)
{
	int count = *(int *)T2B_VA(RVA_REGION_COUNT), n = 0, len = 0, reached = 0;
	float goal[3] = {0};

	if (!*(uint8_t **)T2B_VA(RVA_REGIONS) || count > PLAN_MAX || from < 0 || from >= count || to >= count)
		return 0;
	tele_check_level();
	if (g_scan_pending) {
		__try {
			scan_teleporters(count);
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			t2b_log("nav: fault %08lx finding teleporters", GetExceptionCode());
		}
	}
	if (g_safe_dirty) {
		__try {
			compute_safe(count);
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			t2b_log("nav: fault %08lx finding the main area", GetExceptionCode());
			memset(g_safe, 1, sizeof g_safe);
			g_safe_dirty = 0;
		}
	}
	if (landed && g_is_tele[from])
		from = landing(from, count);
	if (to >= 0)
		to = landing(to, count); /* walking into a teleporter region sends a player on */
	if (++g_gen == 0) {
		memset(g_seen, 0, sizeof g_seen);
		memset(g_closed, 0, sizeof g_closed);
		g_gen = 1;
	}
	if (to >= 0)
		centroid(region_at(node_region(to, count)), goal);
	g_seen[from] = g_gen;
	g_cost[from] = 0.0f;
	g_prev[from] = -1;
	heap_push(&n, from, 0.0f);
	__try {
		while (n > 0) {
			int u = heap_pop(&n), r, sent;
			uint8_t *a;
			float ca[3];

			if (g_closed[u] == g_gen)
				continue;
			g_closed[u] = g_gen;
			reached++;
			if (u == to)
				break;
			r = node_region(u, count);
			a = region_at(r);
			sent = u < count && g_is_tele[u]; /* a teleporter's only way on is where it sends you */
			centroid(a, ca);
			for (int e = 0; e < (sent ? 1 : 3); e++) {
				uint8_t *b;
				int nb, kind = 1;
				float cb[3], dx, dy, dz, cost;

				if (sent) {
					nb = landing(g_tele_dst[g_tele_of[u]], count);
					b = region_at(node_region(nb, count));
				} else {
					b = *(uint8_t **)(a + 0xb8 + 8 * e);
					nb = region_index(b);
					if (!b || nb < 0 || nb >= count || g_deadly[nb] || edge_blocked(r, nb) || !(kind = can_step(a, e, b)))
						continue;
					nb = walk_into(u, nb, count);
				}
				if (g_closed[nb] == g_gen || (g_safe[u] && !g_safe[nb]))
					continue;
				centroid(b, cb);
				dx = cb[0] - ca[0], dy = cb[1] - ca[1], dz = cb[2] - ca[2];
				cost = g_cost[u] + (sent ? 64.0f : sqrtf(dx * dx + dy * dy + dz * dz)) + (kind == 2 ? 256.0f : 0.0f);
				if (g_seen[nb] == g_gen && g_cost[nb] <= cost)
					continue;
				if (n >= 3 * NODE_MAX)
					return 0;
				g_seen[nb] = g_gen;
				g_cost[nb] = cost;
				g_prev[nb] = u;
				dx = goal[0] - cb[0], dy = goal[1] - cb[1], dz = goal[2] - cb[2];
				heap_push(&n, nb, cost + (to >= 0 ? sqrtf(dx * dx + dy * dy + dz * dz) : 0.0f));
			}
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		t2b_log("nav: fault %08lx in a plan", GetExceptionCode());
		return 0;
	}
	if (to < 0)
		return reached;
	if (g_closed[to] != g_gen)
		return 0;
	for (int r = to; r >= 0; r = g_prev[r])
		len++;
	if (len > max)
		return 0;
	for (int r = to, i = len - 1; r >= 0; r = g_prev[r], i--)
		path[i] = node_region(r, count);
	return len;
}

void t2b_nav_centroid(int idx, float c[3])
{
	centroid(region_at(idx), c);
}

/* The engine puts a player at a floor's edge into the wall region below it: count the floor instead. */
int t2b_nav_puppet_region(uint8_t *puppet)
{
	uint8_t *wc = *(uint8_t **)(puppet + 0x188), *a, *best = NULL;
	const float *pos = (const float *)(puppet + 0x20);
	float best_d = 32.0f;

	if (!wc || !(a = *(uint8_t **)(wc + 0x68)))
		return -1;
	__try {
		if (steep(a) && !climbable(a) && pos[2] > min_z(a) + MAX_STEP)
			for (int i = 0; i < 3; i++) {
				uint8_t *b = *(uint8_t **)(a + 0xb8 + 8 * i);
				float d;

				if (b && !steep(b) && (d = fabsf(floor_at(b, pos[0], pos[1]) - pos[2])) < best_d)
					best_d = d, best = b;
			}
	} __except (1) {
	}
	return region_index(best ? best : a);
}

/* Logs every edge out of the area reachable from `from` and why the planner refuses it. */
void t2b_nav_dump(int r)
{
	uint8_t *ra = r >= 0 ? region_at(r) : NULL;

	if (!ra)
		return;
	t2b_log("  region %d: v (%.0f %.0f %.0f) (%.0f %.0f %.0f) (%.0f %.0f %.0f) links %d %d %d", r, vert(ra, 0)[0], vert(ra, 0)[1],
	        vert(ra, 0)[2], vert(ra, 1)[0], vert(ra, 1)[1], vert(ra, 1)[2], vert(ra, 2)[0], vert(ra, 2)[1], vert(ra, 2)[2],
	        region_index(*(uint8_t **)(ra + 0xb8)), region_index(*(uint8_t **)(ra + 0xc0)), region_index(*(uint8_t **)(ra + 0xc8)));
}

void t2b_nav_explain(int from)
{
	int count = *(int *)T2B_VA(RVA_REGION_COUNT), logged = 0;
	char a[256], b[256];

	if (t2b_nav_plan(from, 0, -1, NULL, 0) <= 0)
		return;
	for (int r = 0; r < count && logged < 40; r++) {
		uint8_t *ra = region_at(r);

		if (g_closed[r] != g_gen)
			continue;
		for (int e = 0; e < 3; e++) {
			uint8_t *rb = *(uint8_t **)(ra + 0xb8 + 8 * e);
			int nb = region_index(rb);

			if (!rb || g_closed[nb] == g_gen)
				continue;
			if (g_is_tele[r])
				g_why = "teleporter";
			else if (g_deadly[nb])
				g_why = "deadly";
			else if (can_step(ra, e, rb))
				g_why = g_safe[r] && !g_safe[nb] ? "no way back" : "?";
			t2b_nav_describe(r, a, sizeof a);
			t2b_nav_describe(nb, b, sizeof b);
			t2b_log("explain: %s -> %s: %s (edge %d, rise %.0f)", a, b, g_why, e, g_rise);
			for (int i = 0; i < 3; i++)
				t2b_log("  v%d (%.0f %.0f %.0f) | (%.0f %.0f %.0f)", i, vert(ra, i)[0], vert(ra, i)[1], vert(ra, i)[2],
				        vert(rb, i)[0], vert(rb, i)[1], vert(rb, i)[2]);
			logged++;
		}
	}
}
