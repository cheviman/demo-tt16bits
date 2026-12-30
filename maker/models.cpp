/**
 *    Name:        models.cpp
 *    Description: RUNNERS.BIN, the special stage's players in 3D, from Sonic Mania's models of its own special stage (models.h)
 *    Version:     0.1.0
 *    Created:     30-12-2026
 *    Author:      Sebastian Toyos
 *
 *    license:BSD-3-Clause
 *    The models are COLLADA files, one for each frame: <Name>Jog0 to 16, one of every two, and <Name>Ball, for Sonic and Tails.
 *    The eye is always behind the player, in the same place. So which faces are seen, in what order and in what light is worked out here,
 *    once for each frame, and their points are already on the screen: what is left for src/scene.c is their size and their place.
 *    The fast run isn't taken: it has its arms still, and the original's sprites swing them; and in a jump they are always the ball.
 *    RUNNERS.BIN, big endian: "S2RN", its bytes, and for each character its 13 frames, 9 of the run and 4 of the ball: where its points and
 *    its faces are from the file's start, and how many. A point is x and y, of 16 bits, in 1/16 of a dot from the sprite's centre; a face,
 *    its four points' places in an array of longs and its colour in RGB.
 */
#include "models.h"

#include <algorithm>
#include <array>
#include <map>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <thread>
#include <vector>

extern "C" {
#include "zip.h"
#include "make_disc.h"
}

#define CHARACTERS  2
#define RUN_FRAMES  9
#define BALL_FRAMES 4
#define FILES       (RUN_FRAMES + 1)	// of each character
#define POINTS_MAX  448			// src/scene.c's
#define FILE_ROOM   0xF000		// the same
#define SHADES      8
#define COLOURS     15

static const char *const NAMES[CHARACTERS] = { "Sonic", "Tails" };

// How they are seen, in the Sonic 3 port's globe, whose units are 13.5 for one of Mania's: how far the eye is and how much over them.
static const double UNIT = 13.5, EYE_BACK = 1894, EYE_UP = 2662, FOCAL = 262, SIN = 10749 / 16384.0, COS = 12365 / 16384.0;
static const double AHEAD = EYE_UP * SIN + EYE_BACK * COS, DOWN = EYE_UP * COS - EYE_BACK * SIN;
static const double LEAN = 0.42;		// radians that they are seen from above
static const double SPIN_CENTRE = 14;	// over the ground, what they roll around
static const double AMBIENT = 0.42, DIFFUSE = 0.72;
static const double PI = 3.14159265358979323846;
static const double FLAT = 0.7880107536067220;	// the cosine of 38 degrees: two triangles make a face if they are no further from flat
static const int ZOOM = 3, WIDE = 80 * ZOOM, HIGH = 100 * ZOOM;	// the picture that says what is seen, in dots of a third of the screen's
static const int SEEN = 3;		// of those dots: what shows less isn't drawn
// By eye, beside the original's sprites: dots in one of the globe's units, how far the eye is, and what goes at the sprite's centre or,
// for the run, some dots under it: the foot that is down is then where the sprite's is, and Tails' are of 48 dots and not 56.
static const double RUN_SCALE = 0.108, BALL_SCALE = 0.100, AWAY = 2900, FEET = -60, FEET_DOTS[CHARACTERS] = { 19, 15 };

struct Point {
	double x, y, z;
};
typedef std::vector<Point> Points;
typedef std::array<int, 3> Triangle;
typedef std::array<int, 4> Face;
struct Screen {
	std::vector<double> x, y;
};
struct Model {	// a frame's file
	Points points;
	std::vector<Triangle> triangles;
	std::vector<Triangle> colours;	// of each triangle: red, green and blue, 0 to 255
};
struct Part {	// an animation
	std::vector<Triangle> triangles;
	std::vector<int> colours;
	std::vector<Points> frames;
	bool ball;
};
struct Drawn {
	std::string points, faces;
	int pointCount, faceCount;
};

// ---- the files ----

struct Finder {
	std::string files[CHARACTERS][FILES];
	bool there[CHARACTERS][FILES];
	bool take;
};

static std::string _name(int who, int file)
{
	return std::string(NAMES[who]) + (file < RUN_FRAMES ? "Jog" + std::to_string(file * 2) : "Ball") + ".DAE";
}

static std::string _upper(std::string text)
{
	for (char &c : text)
		c = (char)toupper((unsigned char)c);
	return text;
}

static bool _which(const std::string &path, int &who, int &file)
{
	const size_t slash = path.find_last_of("/\\");
	const std::string name = _upper(slash == std::string::npos ? path : path.substr(slash + 1));
	for (who = 0; who < CHARACTERS; ++who)
		for (file = 0; file < FILES; ++file)
			if (name == _upper(_name(who, file)))
				return true;
	return false;
}

static int _seen_in_zip(void *context, const char *name, size_t length)
{
	Finder &finder = *(Finder *)context;
	int who, file;
	if (!_which(std::string(name, length), who, file) || finder.there[who][file])
		return 0;
	finder.there[who][file] = true;
	return finder.take;
}

static void _taken_of_zip(void *context, const char *name, size_t length, const unsigned char *data, size_t size)
{
	int who, file;
	if (_which(std::string(name, length), who, file))
		((Finder *)context)->files[who][file].assign((const char *)data, size);
}

static int _seen(void *context, const char *path)
{
	Finder &finder = *(Finder *)context;
	const std::string name = _upper(path);
	int who, file;
	if (name.size() > 4 && name.compare(name.size() - 4, 4, ".ZIP") == 0)
		zip_each(path, _seen_in_zip, _taken_of_zip, context);
	else if (_which(path, who, file) && !finder.there[who][file]) {
		finder.there[who][file] = true;
		FILE *input = finder.take ? fopen(path, "rb") : nullptr;
		char block[4096];
		for (size_t got; input && (got = fread(block, 1, sizeof(block), input)) > 0;)
			finder.files[who][file].append(block, got);
		if (input)
			fclose(input);
	}
	return 1;
}

static std::string _find(const char *where, Finder &finder)
{
	int count = 0;
	std::string missing;
	memset(finder.there, 0, sizeof(finder.there));
	const std::string all = where;
	for (size_t at = 0, end; at <= all.size(); at = end + 1) {
		end = std::min(all.find(MODELS_AND, at), all.size());
		disc_each_file(all.substr(at, end - at).c_str(), _seen, &finder);
	}
	for (int who = 0; who < CHARACTERS; ++who)
		for (int file = 0; file < FILES; ++file) {
			count += finder.there[who][file];
			if (!finder.there[who][file] && missing.empty())
				missing = _name(who, file);
		}
	return missing.empty() ? "" : count ? "not whole (no " + missing + ")" : "not found";
}

int models_some(const char *where)
{
	Finder finder;
	finder.take = false;
	_find(where, finder);
	for (int who = 0; who < CHARACTERS; ++who)
		for (int file = 0; file < FILES; ++file)
			if (finder.there[who][file])
				return 1;
	return 0;
}

const char *models_problem(const char *where)
{
	static char problem[64];
	Finder finder;
	finder.take = false;
	snprintf(problem, sizeof(problem), "%s", _find(where, finder).c_str());
	return problem[0] ? problem : nullptr;
}

// ---- COLLADA: what these files have of it ----

// What an element's tag says of an attribute; empty if it isn't there.
static std::string _attribute(const std::string &text, size_t tag, const char *name)
{
	const size_t end = text.find('>', tag);
	const size_t at = text.find(" " + std::string(name) + "=\"", tag);
	if (at == std::string::npos || at > end)
		return "";
	const size_t from = at + strlen(name) + 3;
	return text.substr(from, text.find('"', from) - from);
}

static bool _source(const std::string &text, const std::string &id, std::vector<double> &values, int &stride)
{
	const size_t at = text.find("<source id=\"" + id + "\"");
	const size_t array = at == std::string::npos ? at : text.find("<float_array", at), accessor = array == std::string::npos ? array : text.find("<accessor", array);
	if (accessor == std::string::npos)
		return false;
	stride = atoi(_attribute(text, accessor, "stride").c_str());
	const long count = atol(_attribute(text, array, "count").c_str());
	const char *from = text.c_str() + text.find('>', array) + 1;
	for (long i = 0; i < count; ++i) {
		char *to;
		values.push_back(strtod(from, &to));
		if (to == from)
			return false;
		from = to;
	}
	return stride > 0 && !values.empty();
}

static bool _model(const std::string &text, Model &model)
{
	const size_t mesh = text.find("<triangles"), list = mesh == std::string::npos ? mesh : text.find("<p>", mesh);
	if (list == std::string::npos)
		return false;
	int step = 0, point_at = -1, colour_at = -1, stride, colour_stride;
	std::string point_source, colour_source;
	for (size_t at = text.find("<input", mesh); at < list; at = text.find("<input", at + 1)) {
		const std::string semantic = _attribute(text, at, "semantic"), source = _attribute(text, at, "source");
		const int offset = atoi(_attribute(text, at, "offset").c_str());
		step = std::max(step, offset + 1);
		if (source.empty())
			return false;
		if (semantic == "VERTEX")
			point_at = offset, point_source = source.substr(1);
		else if (semantic == "COLOR" && colour_at < 0)
			colour_at = offset, colour_source = source.substr(1);
	}
	const size_t vertices = text.find("<vertices id=\"" + point_source + "\"");
	const size_t input = vertices == std::string::npos ? vertices : text.find("<input", vertices);
	std::vector<double> points, colours;
	if (point_at < 0 || colour_at < 0 || input == std::string::npos || !_source(text, _attribute(text, input, "source").substr(1), points, stride)
	    || !_source(text, colour_source, colours, colour_stride) || stride < 3 || colour_stride < 3)
		return false;
	for (size_t i = 0; i + 2 < points.size(); i += stride)
		model.points.push_back({ points[i], points[i + 1], points[i + 2] });
	std::vector<long> index;
	for (const char *from = text.c_str() + list + 3;;) {
		char *to;
		const long value = strtol(from, &to, 10);
		if (to == from)
			break;
		index.push_back(value);
		from = to;
	}
	for (size_t i = 0; i + step * 3 <= index.size(); i += step * 3) {
		Triangle triangle;
		int corner[3][3];
		for (int k = 0; k < 3; ++k) {
			const long point = index[i + k * step + point_at], colour = index[i + k * step + colour_at];
			if (point < 0 || (size_t)point >= model.points.size() || colour < 0 || (size_t)(colour + 1) * colour_stride > colours.size())
				return false;
			triangle[k] = (int)point;
			for (int c = 0; c < 3; ++c)
				corner[k][c] = (int)nearbyint(colours[colour * colour_stride + c] * 255);
		}
		// One colour for a triangle: the one that two of its points have, or the middle.
		auto same = [&](int a, int b) { return !memcmp(corner[a], corner[b], sizeof(corner[a])); };
		Triangle one;
		for (int c = 0; c < 3; ++c)
			one[c] = same(1, 2) ? corner[1][c] : same(0, 1) || same(0, 2) ? corner[0][c]
				: (int)nearbyint((corner[0][c] + corner[1][c] + corner[2][c]) / 3.0);
		model.triangles.push_back(triangle);
		model.colours.push_back(one);
	}
	return !model.triangles.empty();
}

// ---- the points ----

static Points _turned(const Points &points, double turn)
{
	const double c = cos(turn), s = sin(turn);
	Points out;
	for (const Point &p : points)
		out.push_back({ p.x, c * p.y - s * p.z, s * p.y + c * p.z });
	return out;
}

// Around their centre, forwards.
static Points _spun(const Points &points, double turn)
{
	Point low = points[0], high = points[0];
	for (const Point &p : points) {
		low = { std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z) };
		high = { std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z) };
	}
	Points out;
	for (const Point &p : points)
		out.push_back({ p.x - (low.x + high.x) / 2, p.y - (low.y + high.y) / 2, p.z - (low.z + high.z) / 2 });
	out = _turned(out, turn);
	for (Point &p : out)
		p.y += SPIN_CENTRE;
	return out;
}

// Points in the eye's axes, x to the right, y down and z away: the picture's dots.
static Screen _project(const Points &points, double height)
{
	const double ahead = AHEAD - height * SIN, down = DOWN - height * COS;
	Screen out;
	for (const Point &p : points) {
		const double k = FOCAL / (ahead + p.z * UNIT);
		out.x.push_back(p.x * UNIT * k * ZOOM + WIDE / 2);
		out.y.push_back(((down + p.y * UNIT) * k - down * FOCAL / ahead) * ZOOM + HIGH * 0.72);
	}
	return out;
}

// The points that are the same in every frame, once; and without the triangles that are left without a side.
static void _weld(Part &part)
{
	std::map<std::vector<long>, int> places;
	std::vector<std::vector<long>> keys;
	for (size_t i = 0; i < part.frames[0].size(); ++i) {
		std::vector<long> key;
		for (const Points &points : part.frames)
			for (double v : { points[i].x, points[i].y, points[i].z })
				key.push_back((long)nearbyint(v * 100));
		places.insert({ key, (int)i });
		keys.push_back(key);
	}
	std::vector<Points> frames(part.frames.size());
	int count = 0;
	for (auto &place : places) {
		for (size_t f = 0; f < frames.size(); ++f)
			frames[f].push_back(part.frames[f][place.second]);
		place.second = count++;
	}
	part.frames = frames;
	std::vector<Triangle> triangles;
	std::vector<int> colours;
	for (size_t t = 0; t < part.triangles.size(); ++t) {
		const Triangle one = { places[keys[part.triangles[t][0]]], places[keys[part.triangles[t][1]]], places[keys[part.triangles[t][2]]] };
		if (one[0] != one[1] && one[1] != one[2] && one[0] != one[2]) {
			triangles.push_back(one);
			colours.push_back(part.colours[t]);
		}
	}
	part.triangles = triangles;
	part.colours = colours;
}

static void _normals(const Points &points, const std::vector<Triangle> &triangles, Points &normals, std::vector<double> &sizes)
{
	for (const Triangle &t : triangles) {
		const Point &a = points[t[0]], &b = points[t[1]], &c = points[t[2]];
		const double ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z, vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
		const double x = uy * vz - uz * vy, y = uz * vx - ux * vz, z = ux * vy - uy * vx, size = sqrt(x * x + y * y + z * z);
		const double by = std::max(size, 1e-9);
		normals.push_back({ x / by, y / by, z / by });
		sizes.push_back(size);
	}
}

// ---- the colours ----

// The colours of all the animations, the nearest ones joined until they fit. Each triangle's is left as its place in the list.
static std::vector<Triangle> _palette(std::vector<Part> &parts, const std::vector<std::vector<Triangle>> &of)
{
	std::map<Triangle, int> places;
	for (const auto &part : of)
		for (const Triangle &colour : part)
			++places[colour];
	std::vector<Triangle> colours;
	std::vector<double> counts;
	for (auto &place : places) {
		colours.push_back(place.first);
		counts.push_back(place.second);
		place.second = (int)colours.size() - 1;
	}
	std::vector<int> joined(colours.size()), kept;
	for (size_t i = 0; i < joined.size(); ++i)
		joined[i] = (int)i, kept.push_back((int)i);
	while (kept.size() > COLOURS) {
		double best = -1;
		size_t to = 0, gone = 0;
		for (size_t i = 0; i < kept.size(); ++i)
			for (size_t j = i + 1; j < kept.size(); ++j) {
				double far = 0;
				for (int c = 0; c < 3; ++c)
					far += (double)(colours[kept[i]][c] - colours[kept[j]][c]) * (colours[kept[i]][c] - colours[kept[j]][c]);
				far *= std::min(counts[kept[i]], counts[kept[j]]);
				if (best < 0 || far < best)
					best = far, to = i, gone = j;
			}
		if (counts[kept[to]] < counts[kept[gone]])
			std::swap(to, gone);
		counts[kept[to]] += counts[kept[gone]];
		std::replace(joined.begin(), joined.end(), kept[gone], kept[to]);
		kept.erase(kept.begin() + gone);
	}
	for (size_t p = 0; p < parts.size(); ++p)
		for (const Triangle &colour : of[p])
			parts[p].colours.push_back((int)(std::lower_bound(kept.begin(), kept.end(), joined[places[colour]]) - kept.begin()));
	std::vector<Triangle> out;
	for (int k : kept)
		out.push_back(colours[k]);
	return out;
}

static unsigned _colour(const Triangle &colour, int shade)
{
	unsigned out = 0x8000;
	for (int c = 0; c < 3; ++c) {
		const double v = colour[c] / 255.0 * (AMBIENT + DIFFUSE * shade / (SHADES - 1));
		out |= (unsigned)std::min(31.0, std::max(0.0, nearbyint(v * 31))) << c * 5;
	}
	return out;
}

// ---- the faces ----

// As many pairs as can be made of what is joined (Edmonds' blossoms), from the ones in `mate`, that has -1 for who is alone.
static void _match(const std::vector<std::vector<int>> &joined, std::vector<int> &mate)
{
	const int count = (int)joined.size();
	std::vector<int> parent, base;
	auto common = [&](int a, int b) {
		std::vector<bool> passed(count);
		for (;;) {
			a = base[a];
			passed[a] = true;
			if (mate[a] < 0)
				break;
			a = parent[mate[a]];
		}
		for (;;) {
			b = base[b];
			if (passed[b])
				return b;
			b = parent[mate[b]];
		}
	};
	for (int root = 0; root < count; ++root) {
		if (mate[root] >= 0)
			continue;
		std::vector<bool> used(count);
		std::vector<int> queue = { root };
		parent.assign(count, -1);
		base.resize(count);
		for (int i = 0; i < count; ++i)
			base[i] = i;
		used[root] = true;
		int found = -1;
		for (size_t q = 0; q < queue.size() && found < 0; ++q) {
			const int v = queue[q];
			for (int to : joined[v]) {
				if (base[v] == base[to] || mate[v] == to)
					continue;
				if (to == root || (mate[to] >= 0 && parent[mate[to]] >= 0)) {
					const int first = common(v, to);
					std::vector<bool> blossom(count);
					auto mark = [&](int a, int child) {
						while (base[a] != first) {
							blossom[base[a]] = blossom[base[mate[a]]] = true;
							parent[a] = child;
							child = mate[a];
							a = parent[mate[a]];
						}
					};
					mark(v, to);
					mark(to, v);
					for (int i = 0; i < count; ++i)
						if (blossom[base[i]]) {
							base[i] = first;
							if (!used[i]) {
								used[i] = true;
								queue.push_back(i);
							}
						}
				}
				else if (parent[to] < 0) {
					parent[to] = v;
					if (mate[to] < 0) {
						found = to;
						break;
					}
					used[mate[to]] = true;
					queue.push_back(mate[to]);
				}
			}
		}
		while (found >= 0) {
			const int before = parent[found], next = mate[before];
			mate[found] = before;
			mate[before] = found;
			found = next;
		}
	}
}

// Four points of the screen, in order: how far the worst corner turns the other way, in dots; 0 if none does.
static double _bent(const Screen &screen, const Face &face)
{
	double left = 0, right = 0;
	for (int k = 0; k < 4; ++k) {
		const int a = face[k], b = face[(k + 1) & 3], c = face[(k + 2) & 3];
		const double turn = (screen.x[b] - screen.x[a]) * (screen.y[c] - screen.y[b]) - (screen.y[b] - screen.y[a]) * (screen.x[c] - screen.x[b]);
		(turn < 0 ? left : right) += fabs(turn);
	}
	auto far = [&](int a, int b) { return hypot(screen.x[a] - screen.x[b], screen.y[a] - screen.y[b]); };
	return std::min(left, right) / std::max(1.0, std::max(far(face[0], face[2]), far(face[1], face[3])));
}

// The triangles in pairs, as many as can be: faces of four points, with one twice for what is left alone; and the triangles of each.
static void _merge(const Part &part, const std::vector<Screen> &screens, std::vector<Face> &faces, std::vector<std::array<int, 2>> &of)
{
	const std::vector<Triangle> &triangles = part.triangles;
	std::map<std::array<int, 2>, std::vector<int>> edges;
	for (size_t t = 0; t < triangles.size(); ++t)
		for (int k = 0; k < 3; ++k) {
			const int u = triangles[t][k], v = triangles[t][(k + 1) % 3];
			edges[{ std::min(u, v), std::max(u, v) }].push_back((int)t);
		}
	std::vector<Points> normals(part.frames.size());
	for (size_t f = 0; f < normals.size(); ++f) {
		std::vector<double> sizes;
		_normals(part.frames[f], triangles, normals[f], sizes);
	}
	std::map<std::array<int, 2>, Face> quads;
	std::vector<std::pair<double, std::array<int, 2>>> order;
	std::vector<std::vector<int>> joined(triangles.size());
	for (const auto &edge : edges) {
		if (edge.second.size() != 2 || part.colours[edge.second[0]] != part.colours[edge.second[1]])
			continue;
		const int s = edge.second[0], t = edge.second[1];
		double flat = 1;
		for (const Points &n : normals)
			flat = std::min(flat, n[s].x * n[t].x + n[s].y * n[t].y + n[s].z * n[t].z);
		if (flat < FLAT)
			continue;
		auto alone = [&](int which) {
			int k = 0;
			while (triangles[which][k] == edge.first[0] || triangles[which][k] == edge.first[1])
				++k;
			return k;
		};
		const int at = alone(s), other = triangles[t][alone(t)];
		if (triangles[s][at] == other)
			continue;
		const Face quad = { triangles[s][at], triangles[s][(at + 1) % 3], other, triangles[s][(at + 2) % 3] };
		if (std::any_of(screens.begin(), screens.end(), [&](const Screen &screen) { return _bent(screen, quad) > 0.8 * ZOOM; }))
			continue;
		const std::array<int, 2> pair = { std::min(s, t), std::max(s, t) };
		if (!quads.count(pair)) {
			joined[s].push_back(t);
			joined[t].push_back(s);
		}
		quads[pair] = quad;
		order.push_back({ -flat, pair });
	}
	// The flattest first, and then as many as there can be.
	std::vector<int> mate(triangles.size(), -1);
	std::sort(order.begin(), order.end());
	for (const auto &one : order)
		if (mate[one.second[0]] < 0 && mate[one.second[1]] < 0) {
			mate[one.second[0]] = one.second[1];
			mate[one.second[1]] = one.second[0];
		}
	_match(joined, mate);
	for (int t = 0; t < (int)triangles.size(); ++t)
		if (mate[t] > t) {
			faces.push_back(quads.at({ t, mate[t] }));
			of.push_back({ t, mate[t] });
		}
	for (int t = 0; t < (int)triangles.size(); ++t)
		if (mate[t] < 0) {
			faces.push_back({ triangles[t][0], triangles[t][1], triangles[t][2], triangles[t][2] });
			of.push_back({ t, t });
		}
}

struct Cover {
	int dot;
	double depth;
	int face;
};

// What covers each dot.
static std::vector<Cover> _raster(const Screen &screen, const Points &eye, const std::vector<Triangle> &triangles, const std::vector<int> &owner)
{
	std::vector<Cover> out;
	for (size_t i = 0; i < triangles.size(); ++i) {
		const Triangle &t = triangles[i];
		const double x0 = screen.x[t[0]], x1 = screen.x[t[1]], x2 = screen.x[t[2]], y0 = screen.y[t[0]], y1 = screen.y[t[1]], y2 = screen.y[t[2]];
		const double z0 = eye[t[0]].z, z1 = eye[t[1]].z, z2 = eye[t[2]].z, area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
		if (fabs(area) < 1e-6)
			continue;
		const int left = std::max(0, (int)std::min(x0, std::min(x1, x2))), right = std::min(WIDE - 1, (int)std::max(x0, std::max(x1, x2)) + 1);
		const int top = std::max(0, (int)std::min(y0, std::min(y1, y2))), bottom = std::min(HIGH - 1, (int)std::max(y0, std::max(y1, y2)) + 1);
		for (int y = top; y <= bottom; ++y)
			for (int x = left; x <= right; ++x) {
				const double u = ((x - x0) * (y2 - y0) - (x2 - x0) * (y - y0)) / area, v = ((x1 - x0) * (y - y0) - (x - x0) * (y1 - y0)) / area;
				if (u >= 0 && v >= 0 && u + v <= 1)
					out.push_back({ y * WIDE + x, z0 + u * (z1 - z0) + v * (z2 - z0), owner[i] });
			}
	}
	std::stable_sort(out.begin(), out.end(), [](const Cover &a, const Cover &b) { return a.dot != b.dot ? a.dot < b.dot : a.depth < b.depth; });
	return out;
}

// What is seen, from the back to the front: each dot's nearest face goes after the others that are drawn there.
static std::vector<int> _order(const std::vector<std::vector<Cover>> &covers, size_t count)
{
	std::vector<int> seen(count), at(count, -1), drawn;
	for (const auto &cover : covers)
		for (size_t i = 0; i < cover.size(); ++i)
			seen[cover[i].face] += !i || cover[i].dot != cover[i - 1].dot;
	for (size_t f = 0; f < count; ++f)
		if (seen[f] >= SEEN) {
			at[f] = (int)drawn.size();
			drawn.push_back((int)f);
		}
	const size_t size = drawn.size();
	std::vector<long> after(size * size), waits(size);	// [a, b]: dots where a has to go after b
	for (const auto &cover : covers) {
		int top = -1;
		for (size_t i = 0; i < cover.size(); ++i) {
			if (!i || cover[i].dot != cover[i - 1].dot)
				top = at[cover[i].face];
			const int under = at[cover[i].face];
			if (top >= 0 && under >= 0 && top != under) {
				++after[top * size + under];
				++waits[top];
			}
		}
	}
	std::vector<bool> gone(size);
	std::vector<int> out;
	for (size_t i = 0; i < size; ++i) {
		size_t next = size;
		for (size_t k = 0; k < size; ++k)
			if (!gone[k] && (next == size || waits[k] < waits[next]))
				next = k;
		gone[next] = true;
		for (size_t k = 0; k < size; ++k)
			waits[k] -= after[k * size + next];
		out.push_back(drawn[next]);
	}
	return out;
}

static void _put16(std::string &to, int value)
{
	to += (char)(value >> 8);
	to += (char)value;
}

static void _put32(std::string &to, unsigned value)
{
	_put16(to, (int)(value >> 16));
	_put16(to, (int)value);
}

static void _draw(int who, Part &part, const std::vector<Triangle> &colours, std::vector<Drawn> &out)
{
	_weld(part);
	std::vector<Points> eyes;
	std::vector<Screen> screens;
	// Rolled up they are seen at three heights, in the globe's units.
	const std::vector<double> heights = part.ball ? std::vector<double>{ 0, 270, 540 } : std::vector<double>{ 0 };
	for (const Points &points : part.frames) {
		eyes.push_back(_turned(points, LEAN));
		for (Point &p : eyes.back())
			p.y = -p.y, p.z = -p.z;
		for (double height : heights)
			screens.push_back(_project(eyes.back(), height));
	}
	std::vector<Face> faces;
	std::vector<std::array<int, 2>> of;
	_merge(part, screens, faces, of);
	std::vector<int> owner(part.triangles.size());
	for (size_t f = 0; f < of.size(); ++f)
		owner[of[f][0]] = owner[of[f][1]] = (int)f;
	const double size = sqrt(0.45 * 0.45 + 0.72 * 0.72 + 0.53 * 0.53);
	const Point light = { -0.45 / size, 0.72 / size, 0.53 / size };
	for (size_t frame = 0; frame < eyes.size(); ++frame) {
		std::vector<std::vector<Cover>> covers;
		for (size_t h = 0; h < heights.size(); ++h)
			covers.push_back(_raster(screens[frame * heights.size() + h], eyes[frame], part.triangles, owner));
		const std::vector<int> listed = _order(covers, faces.size());
		Points normals;
		std::vector<double> sizes;
		_normals(_turned(part.frames[frame], LEAN), part.triangles, normals, sizes);
		auto lit = [&](int t) {
			const Point &n = normals[t];
			const double side = n.z < 0 ? -1 : 1;
			return AMBIENT + DIFFUSE * std::max(0.0, side * (n.x * light.x + n.y * light.y + n.z * light.z));
		};
		// Only the points that this frame shows.
		std::map<int, int> places;
		for (int f : listed)
			for (int point : faces[f])
				places[point] = 0;
		Drawn drawn;
		drawn.pointCount = 0;
		for (auto &place : places) {
			const Point &p = eyes[frame][place.first];
			const double scale = (part.ball ? BALL_SCALE : RUN_SCALE) * AWAY / (AWAY + p.z * UNIT), y = p.y * UNIT;
			place.second = 4 * drawn.pointCount++;
			_put16(drawn.points, (int)nearbyint(p.x * UNIT * scale * 16));
			_put16(drawn.points, (int)nearbyint((part.ball ? (y + SPIN_CENTRE * UNIT) * scale : (y - FEET) * scale + FEET_DOTS[who]) * 16));
		}
		for (int f : listed) {
			const int s = of[f][0], t = of[f][1];
			const double amount = (lit(s) * sizes[s] + lit(t) * sizes[t]) / std::max(sizes[s] + sizes[t], 1e-9);
			const int shade = std::min(SHADES - 1, std::max(0, (int)nearbyint((amount - AMBIENT) / DIFFUSE * (SHADES - 1))));
			for (int point : faces[f])
				_put16(drawn.faces, places[point]);
			_put16(drawn.faces, (int)_colour(colours[part.colours[s]], shade));
		}
		drawn.faceCount = (int)listed.size();
		drawn.faces.resize((drawn.faces.size() + 3) & ~(size_t)3);
		out.push_back(drawn);
	}
}

static std::string _character(int who, const Finder &finder, std::vector<Drawn> &out)
{
	std::vector<Part> parts(2);
	std::vector<std::vector<Triangle>> colours(2);
	for (int file = 0; file < FILES; ++file) {
		const bool ball = file == RUN_FRAMES;
		Part &part = parts[ball];
		Model model;
		if (!_model(finder.files[who][file], model))
			return _name(who, file) + " isn't a model that can be read";
		if (part.frames.empty()) {
			part.ball = ball;
			part.triangles = model.triangles;
			colours[ball] = model.colours;
		}
		else if (model.points.size() != part.frames[0].size())
			return _name(who, file) + " hasn't the points of the run's others";
		if (!ball)
			part.frames.push_back(model.points);
		for (int turn = 0; ball && turn < BALL_FRAMES; ++turn)
			part.frames.push_back(_spun(model.points, -PI / 8 * (turn + 4)));
	}
	const std::vector<Triangle> palette = _palette(parts, colours);
	for (Part &part : parts)
		_draw(who, part, palette, out);
	for (const Drawn &drawn : out)
		if (drawn.pointCount > POINTS_MAX)
			return std::string(NAMES[who]) + " has too many points";
	return "";
}

int models_make(const char *where, const char *to, char *wrong, size_t size)
{
	std::string problem;
	try {
		Finder finder;
		finder.take = true;
		problem = _find(where, finder);
		if (problem.empty()) {
			std::vector<Drawn> made[CHARACTERS];
			std::string said[CHARACTERS];
			std::vector<std::thread> threads;
			for (int who = 0; who < CHARACTERS; ++who)
				threads.emplace_back([&, who] {
					try {
						said[who] = _character(who, finder, made[who]);
					}
					catch (const std::exception &) {
						said[who] = "out of memory";
					}
				});
			for (std::thread &thread : threads)
				thread.join();
			std::string head, body, out;
			const unsigned start = 8 + 12 * CHARACTERS * (RUN_FRAMES + BALL_FRAMES);
			for (int who = 0; who < CHARACTERS; ++who) {
				if (problem.empty())
					problem = said[who];
				for (const Drawn &drawn : made[who]) {
					_put32(head, start + (unsigned)body.size());
					_put32(head, start + (unsigned)(body.size() + drawn.points.size()));
					_put16(head, drawn.pointCount);
					_put16(head, drawn.faceCount);
					body += drawn.points + drawn.faces;
				}
			}
			out = "S2RN";
			_put32(out, start + (unsigned)body.size());
			out += head + body;
			if (problem.empty() && out.size() > FILE_ROOM)
				problem = "the players don't fit in the Saturn's memory";
			if (problem.empty()) {
				FILE *output = fopen(to, "wb");
				const bool written = output && fwrite(out.data(), 1, out.size(), output) == out.size();
				if (!output || fclose(output) || !written)
					problem = std::string(to) + " can't be written";
			}
		}
	}
	catch (const std::exception &) {
		problem = "out of memory";
	}
	snprintf(wrong, size, "%s", problem.c_str());
	return problem.empty();
}
