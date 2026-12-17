#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include "config/config.h"
TEST_CASE("config preserves endpoint identity and safe defaults") {
 ac3dtsbridge::Config c; c.inputEndpointId="capture-id"; c.outputEndpointId="render-id";
 auto copy=ac3dtsbridge::Config::fromJson(c.json());
 CHECK(copy.inputEndpointId==c.inputEndpointId); CHECK(copy.outputEndpointId==c.outputEndpointId);
 CHECK(copy.codec=="ac3"); CHECK(copy.stereoHandling=="preserve"); CHECK_FALSE(copy.autostart);
}
TEST_CASE("invalid settings do not silently overwrite config") {
 auto o=ac3dtsbridge::Config{}.json(); o["schemaVersion"]=99;
 CHECK_THROWS(ac3dtsbridge::Config::fromJson(o));
 o=ac3dtsbridge::Config{}.json(); o["codec"]="dts";
 CHECK_THROWS(ac3dtsbridge::Config::fromJson(o));
}
