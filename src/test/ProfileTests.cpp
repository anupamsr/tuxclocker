#include <iostream>
#include <ProfileManager.hpp>
#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QTemporaryDir>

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

// A clock offset with no automatic mode, so it needs a stored default
struct Offset {
	int value;
	Assignable assignable() {
		return Assignable{[this](AssignmentArgument a) -> std::optional<AssignmentError> {
					  value = std::get<int>(a);
					  return std::nullopt;
				  },
		    RangeInfo{Range<int>{-500, 500}},
		    [this]() -> std::optional<AssignmentArgument> { return value; }};
	}
};

static ProfileStore::Setting setting(const QString &node, int v) {
	return {node, node, v, std::nullopt};
}

int main(int argc, char **argv) {
	QCoreApplication app{argc, argv};
	QTemporaryDir tmp;
	auto config = tmp.filePath("etc"), state = tmp.filePath("var");

	{
		ProfileStore s{config, state};
		CHECK(s.profiles() == QStringList{"Default"});
		CHECK(s.activeProfile() == "Default");
		CHECK(QFile::exists(config + "/profiles/Default.json"));

		CHECK(s.create("../evil").has_value());
		CHECK(s.create("").has_value());
		CHECK(s.create("Default").has_value());
		CHECK(!s.create("Quiet").has_value());
		CHECK(!s.record("Quiet", setting("/a", 5)).has_value());
		CHECK(!s.create("Quiet copy", "Quiet").has_value());
		CHECK(s.profile("Quiet copy")->count("/a") == 1);
		CHECK(s.create("X", "missing").has_value());
		CHECK(!s.rename("Quiet copy", "Loud").has_value());
		CHECK(s.remove("Default").has_value());
		CHECK(s.rename("Default", "Other").has_value());
		CHECK(!s.setActiveProfile("Loud").has_value());
		CHECK(!s.setApplyAtStartup(true).has_value());
		s.setDefaultIfAbsent(setting("/a", 1));
		s.setDefaultIfAbsent(setting("/a", 99));
		CHECK(s.defaultFor("/a")->value.toInt() == 1);
	}
	{
		// Everything survives a restart
		ProfileStore s{config, state};
		CHECK(s.profiles() == (QStringList{"Default", "Loud", "Quiet"}));
		CHECK(s.activeProfile() == "Loud");
		CHECK(s.applyAtStartup());
		CHECK(s.profile("Quiet")->at("/a").value.toInt() == 5);
		CHECK(s.defaultFor("/a")->value.toInt() == 1);
		// Removing the active profile falls back to Default
		CHECK(!s.remove("Loud").has_value());
		CHECK(s.activeProfile() == "Default");
	}
	{
		// A corrupt file doesn't take the others down
		QFile f{config + "/profiles/Broken.json"};
		f.open(QIODevice::WriteOnly);
		f.write("{ not json");
		f.close();
		ProfileStore s{config, state};
		CHECK(s.profiles() == (QStringList{"Default", "Quiet"}));
	}

	// Manager
	QTemporaryDir tmp2;
	ProfileStore store{tmp2.filePath("etc"), tmp2.filePath("var")};
	CurveController curves;
	ProfileManager m{store, curves};
	Offset a{0}, b{0};
	m.registerAssignable("/a", "GPU / A", a.assignable());
	m.registerAssignable("/b", "GPU / B", b.assignable());
	CHECK(store.defaultFor("/a").has_value());

	// Changes are recorded in the active profile
	CHECK(!m.assign("/a", 100).has_value());
	CHECK(a.value == 100);
	CHECK(store.profile("Default")->at("/a").value.toInt() == 100);
	CHECK(m.assign("/missing", 1).has_value());

	// Profile B sets only /b; switching to it must put /a back
	CHECK(!m.create("Gaming", "").has_value());
	CHECK(!m.activate("Gaming").has_value());
	CHECK(a.value == 0);
	CHECK(!m.assign("/b", 50).has_value());
	CHECK(b.value == 50);
	CHECK(!m.activate("Default").has_value());
	CHECK(a.value == 100);
	CHECK(b.value == 0);

	// Resetting restores the captured value and forgets the setting
	CHECK(!m.resetToDefault("/a").has_value());
	CHECK(a.value == 0);
	CHECK(!store.profile("Default")->count("/a"));

	// Removing the active profile applies Default
	CHECK(!m.activate("Gaming").has_value());
	CHECK(b.value == 50);
	CHECK(!m.remove("Gaming").has_value());
	CHECK(b.value == 0);
	CHECK(store.activeProfile() == "Default");
	CHECK(m.remove("Default").has_value());

	// Startup applies the active profile only if asked to
	CHECK(!m.assign("/a", 7).has_value());
	a.value = 0;
	m.applyAtStartup();
	CHECK(a.value == 0);
	CHECK(!m.setApplyAtStartup(true).has_value());
	m.applyAtStartup();
	CHECK(a.value == 7);

	// Legacy import: unknown devices and non-empty existing profiles are skipped, an empty
	// Default is filled, nothing is applied
	{
		QTemporaryDir tmp3;
		ProfileStore store3{tmp3.filePath("etc"), tmp3.filePath("var")};
		CurveController curves3;
		ProfileManager m3{store3, curves3};
		Offset c{0};
		m3.registerAssignable("/c", "GPU / C", c.assignable());
		c.value = 80;
		auto json = QJsonDocument::fromJson(R"({
			"profiles": {
				"Old": [{"node": "/c", "value": 42}, {"node": "/gone", "value": 1}],
				"Default": [{"node": "/c", "value": 1}],
				"bad/name": []
			},
			"defaults": {"/c": 7, "/gone": 3},
			"active": "Old",
			"applyAtStartup": true
		})");
		CHECK(!m3.importLegacy(json.object()).has_value());
		CHECK(store3.profiles() == (QStringList{"Default", "Old"}));
		CHECK(store3.profile("Old")->size() == 1);
		CHECK(store3.profile("Old")->at("/c").name == "GPU / C");
		CHECK(store3.profile("Default")->size() == 1);
		CHECK(store3.profile("Default")->at("/c").value.toInt() == 1);
		// The old GUI's default wins over the value the daemon saw
		CHECK(store3.defaultFor("/c")->value.toInt() == 7);
		CHECK(store3.activeProfile() == "Old");
		CHECK(store3.applyAtStartup());
		CHECK(c.value == 80);
	}

	if (failures)
		std::cerr << failures << " check(s) failed\n";
	return failures ? 1 : 0;
}
