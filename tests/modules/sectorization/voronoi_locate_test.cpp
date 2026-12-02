#include <gtest/gtest.h>

#include "support/test_support.hpp"
#include "urban/modules/sectorization.hpp"

namespace {

using namespace urban::core;
using urban::modules::sectorization::run_voronoi_locate;

Expected<AlgorithmOutput> locate(const Dataset& data, const char* lat, const char* lon) {
    ParamMap params;
    params.set("lat", lat);
    params.set("lon", lon);
    return run_voronoi_locate({data, params});
}

TEST(VoronoiLocate, AssignsNearestStationFromDemoCsv) {
    auto data =
        load_dataset({urban::test::source_dir() / "data" / "demo", {}}, {InputKind::Stations});
    ASSERT_TRUE(data) << format_error(data.error());
    auto out = locate(*data, "19.278", "-99.652");
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_EQ(out->input_size.n, 3u);
    EXPECT_EQ(out->solution.find("station_id")->as_string(), "14");
    EXPECT_DOUBLE_EQ(out->solution.find("distance_m")->as_real(), 0.0);
}

TEST(VoronoiLocate, ProjectsDegreesToMetersBeforeComparing) {
    Dataset data;
    data.set_stations({{"north", "", "", 60.75, 0.0}, {"east", "", "", 60.0, 1.0}});
    auto out = locate(data, "60", "0");
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_EQ(out->solution.find("station_id")->as_string(), "east");
    EXPECT_NEAR(out->solution.find("distance_m")->as_real(), 54966, 2);
}

TEST(VoronoiLocate, BreaksTiesByIdEvenForDuplicateCoordinates) {
    Dataset data;
    data.set_stations({{"Z", "", "", 0.0, 0.0}, {"A", "", "", 0.0, 0.0}});
    auto out = locate(data, "0", "0");
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_EQ(out->solution.find("station_id")->as_string(), "A");
}

TEST(VoronoiLocate, WrapsLongitudeAtTheAntimeridian) {
    Dataset data;
    data.set_stations({{"across", "", "", 0.0, -179.9}, {"same_side", "", "", 0.0, 179.0}});
    auto out = locate(data, "0", "179.9");
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_EQ(out->solution.find("station_id")->as_string(), "across");
    EXPECT_NEAR(out->solution.find("distance_m")->as_real(), 22239, 1);
}

TEST(VoronoiLocate, RejectsOutOfRangeCoordinatesAndEmptyStations) {
    Dataset data;
    data.set_stations({});
    auto latitude = locate(data, "91", "0");
    ASSERT_FALSE(latitude);
    EXPECT_EQ(latitude.error().code, ErrorCode::InvalidArgument);
    auto longitude = locate(data, "0", "-181");
    ASSERT_FALSE(longitude);
    EXPECT_EQ(longitude.error().code, ErrorCode::InvalidArgument);
    auto empty = locate(data, "90", "180");
    ASSERT_FALSE(empty);
    EXPECT_EQ(empty.error().code, ErrorCode::AlgorithmError);
}

}  // namespace
