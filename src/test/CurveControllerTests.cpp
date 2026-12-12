#include <CurveController.hpp>
#include <iostream>
#include <QCoreApplication>

using namespace TuxClocker;
using namespace TuxClocker::Device;

static int failures = 0;

#define CHECK(cond)                                                                                \
	do {                                                                                       \
		if (!(cond)) {                                                                     \
			std::cerr << __FILE__ << ":" << __LINE__ << ": failed: " #cond "\n";      \
			failures++;                                                                \
		}                                                                                  \
	} while (0)

struct Fake {
	int temperature = 50;
	bool readFails = false;
	std::optional<int> fan;
	int resets = 0;

	DynamicReadable readable() {
		return DynamicReadable{[this]() -> ReadResult {
			if (readFails)
				return ReadError::UnknownError;
			return temperature;
		}};
	}
	Assignable assignable(bool withReset = true) {
		auto set = [this](AssignmentArgument a) -> std::optional<AssignmentError> {
			fan = std::get<int>(a);
			return std::nullopt;
		};
		auto get = []() -> std::optional<AssignmentArgument> { return std::nullopt; };
		std::function<std::optional<AssignmentError>()> reset = nullptr;
		if (withReset)
			reset = [this]() -> std::optional<AssignmentError> {
				resets++;
				fan = std::nullopt;
				return std::nullopt;
			};
		return Assignable{set, Range<int>{0, 100}, get, std::nullopt, reset};
	}
};

static CurveSpec spec(Interpolation i = Interpolation::Linear) {
	CurveSpec s;
	s.inputPath = "/temp";
	s.points = {{30, 20}, {80, 100}};
	s.interpolation = i;
	return s;
}

int main(int argc, char **argv) {
	QCoreApplication app{argc, argv};

	Fake f;
	CurveController c;
	c.registerReadable("/temp", f.readable());
	c.registerAssignable("/fan", f.assignable());
	// Not a range
	c.registerAssignable("/mode", Assignable{[](AssignmentArgument) { return std::nullopt; },
					   EnumerationVec{{"Auto", 0}},
					   []() -> std::optional<AssignmentArgument> { return std::nullopt; }});

	// Validation
	CHECK(c.setCurve("/nonexistent", spec()) == AssignmentError::InvalidArgument);
	CHECK(c.setCurve("/mode", spec()) == AssignmentError::InvalidArgument);
	auto badInput = spec();
	badInput.inputPath = "/fan";
	CHECK(c.setCurve("/fan", badInput) == AssignmentError::InvalidArgument);
	auto badPoints = spec();
	badPoints.points = {{1, 1}};
	CHECK(c.setCurve("/fan", badPoints) == AssignmentError::InvalidArgument);
	CHECK(c.state("/fan") == "stopped");

	// Applied immediately: 50 degrees on 30..80 -> 20..100 is 52
	CHECK(!c.setCurve("/fan", spec()).has_value());
	CHECK(f.fan == 52);
	CHECK(c.state("/fan") == "running");
	CHECK(c.curve("/fan").has_value());

	// Replacing doesn't reset the hardware
	f.temperature = 80;
	CHECK(!c.setCurve("/fan", spec()).has_value());
	CHECK(f.fan == 100);
	CHECK(f.resets == 0);

	// A manual value releases the curve without resetting
	c.release("/fan");
	CHECK(c.state("/fan") == "stopped");
	CHECK(f.resets == 0);

	// Clearing resets
	CHECK(!c.setCurve("/fan", spec()).has_value());
	c.clearCurve("/fan");
	CHECK(f.resets == 1);
	CHECK(!f.fan.has_value());
	CHECK(!c.curve("/fan").has_value());

	// stopAll resets what's running, and only that
	CHECK(!c.setCurve("/fan", spec()).has_value());
	c.stopAll();
	CHECK(f.resets == 2);
	c.stopAll();
	CHECK(f.resets == 2);

	if (failures)
		std::cerr << failures << " check(s) failed\n";
	return failures ? 1 : 0;
}
