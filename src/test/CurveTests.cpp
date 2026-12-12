#include <Curve.hpp>
#include <CurveSpec.hpp>
#include <cmath>
#include <iostream>

using namespace TuxClocker;

static int failures = 0;

#define CHECK(cond)                                                                                \
	do {                                                                                       \
		if (!(cond)) {                                                                     \
			std::cerr << __FILE__ << ":" << __LINE__ << ": failed: " #cond "\n";      \
			failures++;                                                                \
		}                                                                                  \
	} while (0)

static bool near(double a, double b) { return std::abs(a - b) < 1e-9; }

static Curve make(std::vector<CurvePoint> p, Interpolation i) { return *Curve::create(p, i); }

static void validation() {
	CHECK(!Curve::create({}, Interpolation::Linear));
	CHECK(!Curve::create({{0, 0}}, Interpolation::Linear));
	CHECK(!Curve::create({{1, 0}, {1, 5}}, Interpolation::Linear));
	CHECK(!Curve::create({{0, 0}, {NAN, 1}}, Interpolation::Linear));
	CHECK(!Curve::create({{0, 0}, {1, INFINITY}}, Interpolation::Monotone));
	// Unsorted input is fine
	auto c = Curve::create({{10, 100}, {0, 0}}, Interpolation::Linear);
	CHECK(c && near(c->evaluate(5), 50));
}

static void linear() {
	auto c = make({{30, 20}, {60, 50}, {80, 100}}, Interpolation::Linear);
	// Clamping
	CHECK(near(c.evaluate(0), 20));
	CHECK(near(c.evaluate(100), 100));
	// Exactly on the points, including interior ones: used to give the first y
	CHECK(near(c.evaluate(30), 20));
	CHECK(near(c.evaluate(60), 50));
	CHECK(near(c.evaluate(80), 100));
	// Between
	CHECK(near(c.evaluate(45), 35));
	CHECK(near(c.evaluate(70), 75));
}

static void monotone() {
	auto points = std::vector<CurvePoint>{{30, 25}, {50, 30}, {60, 60}, {70, 65}, {90, 100}};
	auto c = make(points, Interpolation::Monotone);
	// Passes through the points
	for (auto &p : points)
		CHECK(near(c.evaluate(p.x), p.y));
	// Never overshoots a segment and never decreases between rising points
	double prev = c.evaluate(30);
	for (double x = 30; x <= 90; x += 0.1) {
		double y = c.evaluate(x);
		CHECK(y >= prev - 1e-9);
		CHECK(y >= 25 - 1e-9 && y <= 100 + 1e-9);
		for (size_t i = 0; i + 1 < points.size(); i++)
			if (x >= points[i].x && x <= points[i + 1].x)
				CHECK(y >= points[i].y - 1e-9 && y <= points[i + 1].y + 1e-9);
		prev = y;
	}
	// Smooth, so differs from linear in the middle of a segment
	auto lin = make(points, Interpolation::Linear);
	CHECK(!near(c.evaluate(55), lin.evaluate(55)));

	// A flat part stays flat
	auto flat = make({{0, 10}, {10, 10}, {20, 50}}, Interpolation::Monotone);
	for (double x = 0; x <= 10; x += 0.5)
		CHECK(near(flat.evaluate(x), 10));

	// Two points: a straight line
	auto two = make({{0, 0}, {10, 100}}, Interpolation::Monotone);
	CHECK(near(two.evaluate(2.5), 25));
}

static void specJson() {
	CurveSpec spec;
	spec.inputPath = "/a/b";
	spec.points = {{30, 20}, {80, 100}};
	spec.interpolation = Interpolation::Monotone;
	spec.hysteresis = 3;
	auto back = CurveSpec::fromJson(spec.toJsonString());
	CHECK(back.has_value());
	if (back) {
		CHECK(back->inputPath == "/a/b");
		CHECK(back->points.size() == 2 && back->points[1].y == 100);
		CHECK(back->interpolation == Interpolation::Monotone);
		CHECK(near(back->hysteresis, 3));
	}

	// Pre-1.7 form: "path", a "range", no interpolation/hysteresis
	auto old = CurveSpec::fromJson(
	    QString{R"({"path":"/x","range":{"type":"int","min":0,"max":100},"points":[[30,20],[80,100]]})"});
	CHECK(old.has_value());
	if (old) {
		CHECK(old->inputPath == "/x");
		CHECK(old->interpolation == Interpolation::Linear);
		CHECK(near(old->hysteresis, 2));
	}

	// Malformed
	CHECK(!CurveSpec::fromJson(QString{"nonsense"}));
	CHECK(!CurveSpec::fromJson(QString{R"({"input":"/x","points":[[1,2]]})"}));
	CHECK(!CurveSpec::fromJson(QString{R"({"input":"/x","points":[[1,2],[1,3]]})"}));
	CHECK(!CurveSpec::fromJson(QString{R"({"input":"/x","points":[[1,2],[3,4]],"interpolation":"spline"})"}));
	CHECK(!CurveSpec::fromJson(QString{R"({"input":"/x","points":[[1,2],[3,4]],"hysteresis":-1})"}));
	CHECK(!CurveSpec::fromJson(QString{R"({"points":[[1,2],[3,4]]})"}));
}

int main() {
	validation();
	linear();
	monotone();
	specJson();
	if (failures)
		std::cerr << failures << " check(s) failed\n";
	return failures ? 1 : 0;
}
