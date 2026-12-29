
#include <algorithm>

#include <gtest/gtest.h>

#include "geoarrow/geoarrow.h"

#include "geoarrow/wkx_testing.hpp"

static int AppendGeometryCallback(GeoArrowGeometryView geom, void* data,
                                  GeoArrowError* error) {
  return GeoArrowArrayWriterAppend(static_cast<GeoArrowArrayWriter*>(data), geom, error);
}

static int CopyGeometryCallback(GeoArrowGeometryView geom, void* data, GeoArrowError*) {
  return GeoArrowGeometryDeepCopy(geom, static_cast<GeoArrowGeometry*>(data));
}

static void ExpectGeometryCallbacks(GeoArrowArrayReader* reader, int64_t length,
                                    const std::vector<std::string>& expected) {
  GeoArrowArrayWriter writer;
  ASSERT_EQ(GeoArrowArrayWriterInitFromType(&writer, GEOARROW_TYPE_WKT), GEOARROW_OK);
  ASSERT_EQ(GeoArrowArrayWriterSetFlatMultipoint(&writer, 0), GEOARROW_OK);
  GeoArrowError error{};
  ASSERT_EQ(GeoArrowArrayReaderVisitGeometry(reader, 0, length, AppendGeometryCallback,
                                             &writer, &error),
            GEOARROW_OK)
      << error.message;
  ArrowArray result;
  ASSERT_EQ(GeoArrowArrayWriterFinish(&writer, &result, &error), GEOARROW_OK);
  GeoArrowArrayWriterReset(&writer);
  GeoArrowArrayReader result_reader;
  ASSERT_EQ(GeoArrowArrayReaderInitFromType(&result_reader, GEOARROW_TYPE_WKT),
            GEOARROW_OK);
  ASSERT_EQ(GeoArrowArrayReaderSetArray(&result_reader, &result, &error), GEOARROW_OK);
  WKXTester tester;
  ASSERT_EQ(GeoArrowArrayReaderVisit(&result_reader, 0, length, tester.WKTVisitor()),
            GEOARROW_OK);
  EXPECT_EQ(tester.WKTValues("null"), expected);
  GeoArrowArrayReaderReset(&result_reader);
  ArrowArrayRelease(&result);
}

TEST(ArrayReaderTest, ArrayReaderTestInit) {
  struct GeoArrowArrayReader reader;
  ASSERT_EQ(GeoArrowArrayReaderInitFromType(&reader, GEOARROW_TYPE_POINT), GEOARROW_OK);
  GeoArrowArrayReaderReset(&reader);

  struct ArrowSchema schema;
  ASSERT_EQ(GeoArrowSchemaInitExtension(&schema, GEOARROW_TYPE_POINT), GEOARROW_OK);
  ASSERT_EQ(GeoArrowArrayReaderInitFromSchema(&reader, &schema, nullptr), GEOARROW_OK);

  const struct GeoArrowArrayView* view = nullptr;
  ASSERT_EQ(GeoArrowArrayReaderArrayView(&reader, &view), GEOARROW_OK);
  ASSERT_NE(view, nullptr);
  ASSERT_EQ(view->schema_view.type, GEOARROW_TYPE_POINT);

  GeoArrowArrayReaderReset(&reader);
  ArrowSchemaRelease(&schema);
}

TEST(ArrayReaderTest, ArrayReaderTestVisitWKT) {
  struct ArrowSchema schema;
  struct ArrowArray array;
  for (auto type : {GEOARROW_TYPE_WKT, GEOARROW_TYPE_LARGE_WKT, GEOARROW_TYPE_WKT_VIEW}) {
    SCOPED_TRACE(type);

    // Build the array for [POINT (30 10), null]
    ASSERT_EQ(GeoArrowSchemaInitExtension(&schema, type), GEOARROW_OK);
    ASSERT_EQ(ArrowArrayInitFromSchema(&array, &schema, nullptr), GEOARROW_OK);
    ASSERT_EQ(ArrowArrayStartAppending(&array), GEOARROW_OK);

    ASSERT_EQ(ArrowArrayAppendString(&array, ArrowCharView("POINT (30 10)")),
              GEOARROW_OK);
    ASSERT_EQ(ArrowArrayAppendNull(&array, 1), GEOARROW_OK);

    ASSERT_EQ(ArrowArrayFinishBuildingDefault(&array, nullptr), GEOARROW_OK);

    // Check its contents
    WKXTester tester;
    struct GeoArrowArrayReader reader;
    ASSERT_EQ(GeoArrowArrayReaderInitFromSchema(&reader, &schema, nullptr), GEOARROW_OK);
    EXPECT_EQ(GeoArrowArrayReaderSetArray(&reader, &array, nullptr), GEOARROW_OK);

    // Check visit of zero length
    EXPECT_EQ(GeoArrowArrayReaderVisit(&reader, 0, 0, tester.WKTVisitor()), GEOARROW_OK);
    EXPECT_EQ(tester.WKTValues("<null value>"), std::vector<std::string>());

    // Check visit
    EXPECT_EQ(GeoArrowArrayReaderVisit(&reader, 0, array.length, tester.WKTVisitor()),
              GEOARROW_OK);
    auto values = tester.WKTValues("<null value>");
    ASSERT_EQ(values.size(), 2);
    EXPECT_EQ(values[0], "POINT (30 10)");
    EXPECT_EQ(values[1], "<null value>");

    schema.release(&schema);
    array.release(&array);
    GeoArrowArrayReaderReset(&reader);
  }
}

TEST(ArrayReaderTest, ArrayReaderTestVisitWKB) {
  struct ArrowSchema schema;
  struct ArrowArray array;

  for (auto type : {GEOARROW_TYPE_WKB, GEOARROW_TYPE_LARGE_WKB, GEOARROW_TYPE_WKB_VIEW}) {
    SCOPED_TRACE(type);
    std::vector<uint8_t> point({0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00,
                                0x00, 0x00, 0x00, 0x00, 0x3e, 0x40, 0x00,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x24, 0x40});
    struct ArrowBufferView point_view;
    point_view.data.as_uint8 = point.data();
    point_view.size_bytes = point.size();

    // Build the array for [POINT (30 10), null]
    ASSERT_EQ(GeoArrowSchemaInitExtension(&schema, type), GEOARROW_OK);
    ASSERT_EQ(ArrowArrayInitFromSchema(&array, &schema, nullptr), GEOARROW_OK);
    ASSERT_EQ(ArrowArrayStartAppending(&array), GEOARROW_OK);

    ASSERT_EQ(ArrowArrayAppendBytes(&array, point_view), GEOARROW_OK);
    ASSERT_EQ(ArrowArrayAppendNull(&array, 1), GEOARROW_OK);

    ASSERT_EQ(ArrowArrayFinishBuildingDefault(&array, nullptr), GEOARROW_OK);

    // Check its contents
    WKXTester tester;
    struct GeoArrowArrayReader reader;
    ASSERT_EQ(GeoArrowArrayReaderInitFromSchema(&reader, &schema, nullptr), GEOARROW_OK);
    EXPECT_EQ(GeoArrowArrayReaderSetArray(&reader, &array, nullptr), GEOARROW_OK);

    // Check visit of zero length
    EXPECT_EQ(GeoArrowArrayReaderVisit(&reader, 0, 0, tester.WKTVisitor()), GEOARROW_OK);
    EXPECT_EQ(tester.WKTValues("<null value>"), std::vector<std::string>());

    // Check visit
    EXPECT_EQ(GeoArrowArrayReaderVisit(&reader, 0, array.length, tester.WKTVisitor()),
              GEOARROW_OK);
    auto values = tester.WKTValues("<null value>");
    ASSERT_EQ(values.size(), 2);
    EXPECT_EQ(values[0], "POINT (30 10)");
    EXPECT_EQ(values[1], "<null value>");

    schema.release(&schema);
    array.release(&array);
    GeoArrowArrayReaderReset(&reader);
  }
}

TEST(ArrayReaderTest, ArrayReaderTestVisitGeoArrow) {
  struct ArrowSchema schema;
  struct ArrowArray array;
  enum GeoArrowType type = GEOARROW_TYPE_POINT;

  // Build the array for [POINT (30 10), null]
  ASSERT_EQ(GeoArrowSchemaInitExtension(&schema, type), GEOARROW_OK);
  ASSERT_EQ(ArrowArrayInitFromSchema(&array, &schema, nullptr), GEOARROW_OK);
  ASSERT_EQ(ArrowArrayStartAppending(&array), GEOARROW_OK);

  ASSERT_EQ(ArrowArrayAppendDouble(array.children[0], 30), GEOARROW_OK);
  ASSERT_EQ(ArrowArrayAppendDouble(array.children[1], 10), GEOARROW_OK);
  ASSERT_EQ(ArrowArrayFinishElement(&array), GEOARROW_OK);
  ASSERT_EQ(ArrowArrayAppendNull(&array, 1), GEOARROW_OK);

  ASSERT_EQ(ArrowArrayFinishBuildingDefault(&array, nullptr), GEOARROW_OK);

  // Check its contents
  WKXTester tester;
  struct GeoArrowArrayReader reader;
  ASSERT_EQ(GeoArrowArrayReaderInitFromSchema(&reader, &schema, nullptr), GEOARROW_OK);
  EXPECT_EQ(GeoArrowArrayReaderSetArray(&reader, &array, nullptr), GEOARROW_OK);
  // Check visit of zero length
  EXPECT_EQ(GeoArrowArrayReaderVisit(&reader, 0, 0, tester.WKTVisitor()), GEOARROW_OK);
  EXPECT_EQ(tester.WKTValues("<null value>"), std::vector<std::string>());

  // Check visit

  EXPECT_EQ(GeoArrowArrayReaderVisit(&reader, 0, array.length, tester.WKTVisitor()),
            GEOARROW_OK);
  auto values = tester.WKTValues("<null value>");
  ASSERT_EQ(values.size(), 2);
  EXPECT_EQ(values[0], "POINT (30 10)");
  EXPECT_EQ(values[1], "<null value>");

  schema.release(&schema);
  array.release(&array);
  GeoArrowArrayReaderReset(&reader);
}

TEST(ArrayReaderTest, VisitSerializedGeometry) {
  WKXTester tester;
  const std::vector<std::string> wkts = {
      "POINT (1 2)", "LINESTRING (1 2, 3 4)", "POINT EMPTY",
      "GEOMETRYCOLLECTION (POINT Z (1 2 3), LINESTRING Z (4 5 6, 7 8 9))"};
  for (auto type : {GEOARROW_TYPE_WKT, GEOARROW_TYPE_LARGE_WKT, GEOARROW_TYPE_WKT_VIEW,
                    GEOARROW_TYPE_WKB, GEOARROW_TYPE_LARGE_WKB, GEOARROW_TYPE_WKB_VIEW}) {
    SCOPED_TRACE(type);
    bool is_wkt = type == GEOARROW_TYPE_WKT || type == GEOARROW_TYPE_LARGE_WKT ||
                  type == GEOARROW_TYPE_WKT_VIEW;
    ArrowSchema schema;
    ArrowArray array;
    ASSERT_EQ(GeoArrowSchemaInitExtension(&schema, type), GEOARROW_OK);
    ASSERT_EQ(ArrowArrayInitFromSchema(&array, &schema, nullptr), GEOARROW_OK);
    ASSERT_EQ(ArrowArrayStartAppending(&array), GEOARROW_OK);
    ASSERT_EQ(ArrowArrayAppendNull(&array, 1), GEOARROW_OK);
    for (const auto& wkt : wkts) {
      if (is_wkt) {
        ASSERT_EQ(ArrowArrayAppendString(&array, ArrowCharView(wkt.c_str())),
                  GEOARROW_OK);
      } else {
        auto wkb = tester.AsWKB(wkt);
        ArrowBufferView bytes;
        bytes.data.as_uint8 = wkb.data();
        bytes.size_bytes = static_cast<int64_t>(wkb.size());
        ASSERT_EQ(ArrowArrayAppendBytes(&array, bytes), GEOARROW_OK);
      }
    }
    ASSERT_EQ(ArrowArrayAppendNull(&array, 1), GEOARROW_OK);
    ASSERT_EQ(ArrowArrayFinishBuildingDefault(&array, nullptr), GEOARROW_OK);
    // Both the slice offset and the visit offset must be applied exactly once.
    array.offset = 1;
    array.length -= 1;
    GeoArrowArrayReader reader;
    GeoArrowGeometry saved;
    ASSERT_EQ(GeoArrowArrayReaderInitFromSchema(&reader, &schema, nullptr), GEOARROW_OK);
    ASSERT_EQ(GeoArrowGeometryInit(&saved), GEOARROW_OK);
    GeoArrowError error{};
    EXPECT_EQ(GeoArrowArrayReaderVisitGeometry(&reader, 0, 1, CopyGeometryCallback,
                                               &saved, &error),
              EINVAL);
    ASSERT_EQ(GeoArrowArrayReaderSetArray(&reader, &array, &error), GEOARROW_OK);
    ASSERT_EQ(GeoArrowArrayReaderVisitGeometry(&reader, 0, 1, CopyGeometryCallback,
                                               &saved, &error),
              GEOARROW_OK);
    auto callback_expected = wkts;
    callback_expected.push_back("null");
    ExpectGeometryCallbacks(&reader, array.length, callback_expected);
    ExpectGeometryCallbacks(&reader, array.length, callback_expected);
    GeoArrowArrayReaderReset(&reader);
    // A retained deep copy survives subsequent batches and reader destruction.
    EXPECT_EQ(tester.AsWKT(saved), wkts[0]);
    GeoArrowGeometryReset(&saved);
    ArrowArrayRelease(&array);
    ArrowSchemaRelease(&schema);
  }
}

TEST(ArrayReaderTest, VisitOppositeEndianWKB) {
  WKXTester tester;
  auto wkb = tester.AsWKB("POINT ZM (1 2 3 4)");
  wkb[0] = !wkb[0];
  std::reverse(wkb.begin() + 1, wkb.begin() + 5);
  for (size_t i = 5; i < wkb.size(); i += 8) {
    std::reverse(wkb.begin() + i, wkb.begin() + i + 8);
  }
  ArrowArray array;
  ASSERT_EQ(ArrowArrayInitFromType(&array, NANOARROW_TYPE_BINARY), GEOARROW_OK);
  ASSERT_EQ(ArrowArrayStartAppending(&array), GEOARROW_OK);
  ArrowBufferView bytes;
  bytes.data.as_uint8 = wkb.data();
  bytes.size_bytes = static_cast<int64_t>(wkb.size());
  ASSERT_EQ(ArrowArrayAppendBytes(&array, bytes), GEOARROW_OK);
  ASSERT_EQ(ArrowArrayFinishBuildingDefault(&array, nullptr), GEOARROW_OK);
  GeoArrowArrayReader reader;
  ASSERT_EQ(GeoArrowArrayReaderInitFromType(&reader, GEOARROW_TYPE_WKB), GEOARROW_OK);
  ASSERT_EQ(GeoArrowArrayReaderSetArray(&reader, &array, nullptr), GEOARROW_OK);
  GeoArrowGeometry retained;
  ASSERT_EQ(GeoArrowGeometryInit(&retained), GEOARROW_OK);
  ASSERT_EQ(GeoArrowArrayReaderVisitGeometry(&reader, 0, 1, CopyGeometryCallback,
                                             &retained, nullptr),
            GEOARROW_OK);
  EXPECT_EQ(retained.root->flags, 0);
  EXPECT_EQ(tester.AsWKT(retained), "POINT ZM (1 2 3 4)");
  GeoArrowGeometryReset(&retained);
  for (auto type : {GEOARROW_TYPE_WKT, GEOARROW_TYPE_WKB, GEOARROW_TYPE_POINT_ZM,
                    GEOARROW_TYPE_INTERLEAVED_POINT_ZM}) {
    GeoArrowArrayWriter writer;
    ArrowArray output;
    ASSERT_EQ(GeoArrowArrayWriterInitFromType(&writer, type), GEOARROW_OK);
    struct Context {
      GeoArrowArrayWriter* writer;
      const uint8_t* coords;
    } context{&writer, static_cast<const uint8_t*>(array.buffers[2]) + 5};
    auto append = [](GeoArrowGeometryView geom, void* data, GeoArrowError* error) {
      auto ctx = static_cast<Context*>(data);
      EXPECT_EQ(geom.root->coords[0], ctx->coords);
      EXPECT_EQ(geom.root->flags, GEOARROW_GEOMETRY_NODE_FLAG_SWAP_ENDIAN);
      return GeoArrowArrayWriterAppend(ctx->writer, geom, error);
    };
    ASSERT_EQ(GeoArrowArrayReaderVisitGeometry(&reader, 0, 1, append, &context, nullptr),
              GEOARROW_OK);
    ASSERT_EQ(GeoArrowArrayWriterFinish(&writer, &output, nullptr), GEOARROW_OK);
    GeoArrowArrayWriterReset(&writer);
    GeoArrowArrayReader output_reader;
    ASSERT_EQ(GeoArrowArrayReaderInitFromType(&output_reader, type), GEOARROW_OK);
    ASSERT_EQ(GeoArrowArrayReaderSetArray(&output_reader, &output, nullptr), GEOARROW_OK);
    ASSERT_EQ(GeoArrowArrayReaderVisit(&output_reader, 0, 1, tester.WKTVisitor()),
              GEOARROW_OK);
    EXPECT_EQ(tester.WKTValue(), "POINT ZM (1 2 3 4)");
    GeoArrowArrayReaderReset(&output_reader);
    ArrowArrayRelease(&output);
  }
  GeoArrowArrayReaderReset(&reader);
  ArrowArrayRelease(&array);
}

TEST(ArrayReaderTest, VisitLargeWKTGeometry) {
  // Exercise multiple WKT coordinate-cache flushes and geometry reallocations.
  std::string text = "LINESTRING (1 2";
  for (int i = 1; i < 1024; i++) text += ", 3 4";
  text += ')';
  ArrowArray array;
  ASSERT_EQ(ArrowArrayInitFromType(&array, NANOARROW_TYPE_STRING), GEOARROW_OK);
  ASSERT_EQ(ArrowArrayStartAppending(&array), GEOARROW_OK);
  ASSERT_EQ(ArrowArrayAppendString(&array, ArrowCharView(text.c_str())), GEOARROW_OK);
  ASSERT_EQ(ArrowArrayFinishBuildingDefault(&array, nullptr), GEOARROW_OK);
  GeoArrowArrayReader reader;
  GeoArrowGeometry geom;
  ASSERT_EQ(GeoArrowGeometryInit(&geom), GEOARROW_OK);
  ASSERT_EQ(GeoArrowArrayReaderInitFromType(&reader, GEOARROW_TYPE_WKT), GEOARROW_OK);
  ASSERT_EQ(GeoArrowArrayReaderSetArray(&reader, &array, nullptr), GEOARROW_OK);
  ASSERT_EQ(GeoArrowArrayReaderVisitGeometry(&reader, 0, 1, CopyGeometryCallback, &geom,
                                             nullptr),
            GEOARROW_OK);
  GeoArrowArrayReaderReset(&reader);
  ArrowArrayRelease(&array);
  WKXTester tester;
  EXPECT_EQ(tester.AsWKT(geom), text);
  GeoArrowGeometryReset(&geom);
}

TEST(ArrayReaderTest, PolygonRingFlags) {
  WKXTester tester;
  const uint8_t shell = GEOARROW_GEOMETRY_NODE_FLAG_SHELL;
  const uint8_t hole = GEOARROW_GEOMETRY_NODE_FLAG_HOLE;
  for (auto dimensions : {GEOARROW_DIMENSIONS_XY, GEOARROW_DIMENSIONS_XYZ,
                          GEOARROW_DIMENSIONS_XYM, GEOARROW_DIMENSIONS_XYZM}) {
    const std::string dims = dimensions == GEOARROW_DIMENSIONS_XY    ? ""
                             : dimensions == GEOARROW_DIMENSIONS_XYZ ? " Z"
                             : dimensions == GEOARROW_DIMENSIONS_XYM ? " M"
                                                                     : " ZM";
    const std::string extra = dimensions == GEOARROW_DIMENSIONS_XY     ? ""
                              : dimensions == GEOARROW_DIMENSIONS_XYZM ? " 1 2"
                                                                       : " 1";
    const std::string ring =
        "(0 0" + extra + ", 4 0" + extra + ", 0 4" + extra + ", 0 0" + extra + ")";
    for (auto geometry_type :
         {GEOARROW_GEOMETRY_TYPE_POLYGON, GEOARROW_GEOMETRY_TYPE_MULTIPOLYGON,
          GEOARROW_GEOMETRY_TYPE_MULTILINESTRING}) {
      const std::string name = geometry_type == GEOARROW_GEOMETRY_TYPE_POLYGON ? "POLYGON"
                               : geometry_type == GEOARROW_GEOMETRY_TYPE_MULTIPOLYGON
                                   ? "MULTIPOLYGON"
                                   : "MULTILINESTRING";
      std::string wkt;
      std::vector<uint8_t> flags;
      if (geometry_type == GEOARROW_GEOMETRY_TYPE_POLYGON) {
        wkt = name + dims + " (EMPTY, " + ring + ", " + ring + ", EMPTY)";
        flags = {0, shell, hole, hole, hole};
      } else if (geometry_type == GEOARROW_GEOMETRY_TYPE_MULTIPOLYGON) {
        wkt = name + dims + " (EMPTY, (EMPTY, " + ring + ", EMPTY), (" + ring + ", " +
              ring + "))";
        flags = {0, 0, 0, shell, hole, hole, 0, shell, hole};
      } else {
        wkt = name + dims + " (" + ring + ", EMPTY, " + ring + ")";
        flags = {0, 0, 0, 0};
      }
      for (auto type :
           {GEOARROW_TYPE_WKT, GEOARROW_TYPE_LARGE_WKT, GEOARROW_TYPE_WKT_VIEW,
            GEOARROW_TYPE_WKB, GEOARROW_TYPE_LARGE_WKB, GEOARROW_TYPE_WKB_VIEW,
            GeoArrowMakeType(geometry_type, dimensions, GEOARROW_COORD_TYPE_SEPARATE),
            GeoArrowMakeType(geometry_type, dimensions,
                             GEOARROW_COORD_TYPE_INTERLEAVED)}) {
        SCOPED_TRACE(type);
        SCOPED_TRACE(wkt);
        const std::vector<std::string> values = {wkt, "null", name + dims + " EMPTY",
                                                 wkt};
        bool is_wkt = type == GEOARROW_TYPE_WKT || type == GEOARROW_TYPE_LARGE_WKT ||
                      type == GEOARROW_TYPE_WKT_VIEW;
        bool is_wkb = type == GEOARROW_TYPE_WKB || type == GEOARROW_TYPE_LARGE_WKB ||
                      type == GEOARROW_TYPE_WKB_VIEW;
        ArrowArray array;
        if (is_wkt || is_wkb) {
          ArrowSchema schema;
          ASSERT_EQ(GeoArrowSchemaInitExtension(&schema, type), GEOARROW_OK);
          ASSERT_EQ(ArrowArrayInitFromSchema(&array, &schema, nullptr), GEOARROW_OK);
          ArrowSchemaRelease(&schema);
          ASSERT_EQ(ArrowArrayStartAppending(&array), GEOARROW_OK);
          for (const auto& value : values) {
            if (value == "null") {
              ASSERT_EQ(ArrowArrayAppendNull(&array, 1), GEOARROW_OK);
            } else if (is_wkt) {
              ASSERT_EQ(ArrowArrayAppendString(&array, ArrowCharView(value.c_str())),
                        GEOARROW_OK);
            } else {
              auto wkb = tester.AsWKB(value);
              ArrowBufferView bytes;
              bytes.data.as_uint8 = wkb.data();
              bytes.size_bytes = static_cast<int64_t>(wkb.size());
              ASSERT_EQ(ArrowArrayAppendBytes(&array, bytes), GEOARROW_OK);
            }
          }
          ASSERT_EQ(ArrowArrayFinishBuildingDefault(&array, nullptr), GEOARROW_OK);
        } else {
          GeoArrowArrayWriter writer;
          ASSERT_EQ(GeoArrowArrayWriterInitFromType(&writer, type), GEOARROW_OK);
          for (const auto& value : values) {
            if (value == "null") {
              ASSERT_EQ(GeoArrowArrayWriterAppendNull(&writer), GEOARROW_OK);
            } else {
              ASSERT_EQ(GeoArrowArrayWriterAppend(
                            &writer, GeoArrowGeometryAsView(&tester.AsGeometry(value)),
                            nullptr),
                        GEOARROW_OK);
            }
          }
          ASSERT_EQ(GeoArrowArrayWriterFinish(&writer, &array, nullptr), GEOARROW_OK);
          GeoArrowArrayWriterReset(&writer);
        }
        GeoArrowArrayReader reader;
        ASSERT_EQ(GeoArrowArrayReaderInitFromType(&reader, type), GEOARROW_OK);
        ASSERT_EQ(GeoArrowArrayReaderSetArray(&reader, &array, nullptr), GEOARROW_OK);
        struct Context {
          const std::vector<uint8_t>* flags;
          int index;
        } context{&flags, 0};
        auto callback = [](GeoArrowGeometryView geom, void* data, GeoArrowError*) {
          auto ctx = static_cast<Context*>(data);
          const std::vector<uint8_t> empty_flags{0};
          const auto& expected =
              ctx->index == 0 || ctx->index == 3 ? *ctx->flags : empty_flags;
          ctx->index++;
          EXPECT_EQ(geom.size_nodes, static_cast<int64_t>(expected.size()));
          if (geom.size_nodes != static_cast<int64_t>(expected.size())) return EINVAL;
          for (int64_t i = 0; i < geom.size_nodes; i++) {
            EXPECT_EQ(geom.root[i].flags, expected[i]);
          }
          return GEOARROW_OK;
        };
        ASSERT_EQ(
            GeoArrowArrayReaderVisitGeometry(&reader, 0, 4, callback, &context, nullptr),
            GEOARROW_OK);
        EXPECT_EQ(context.index, 4);

        // Scalar native access uses the same flags, including empty rings.
        if (GeoArrowGeometryTypeFromType(type) == geometry_type) {
          const GeoArrowArrayView* view;
          ASSERT_EQ(GeoArrowArrayReaderArrayView(&reader, &view), GEOARROW_OK);
          GeoArrowGeometry geom;
          ASSERT_EQ(GeoArrowGeometryInit(&geom), GEOARROW_OK);
          ASSERT_EQ(GeoArrowArrayViewGetGeometry(view, 0, &geom), GEOARROW_OK);
          context.index = 0;
          EXPECT_EQ(callback(GeoArrowGeometryAsView(&geom), &context, nullptr),
                    GEOARROW_OK);
          GeoArrowGeometryReset(&geom);
        }
        GeoArrowArrayReaderReset(&reader);
        ArrowArrayRelease(&array);
      }
    }
  }
}

TEST(ArrayReaderTest, GeometryCallbackControlFlow) {
  for (auto type : {GEOARROW_TYPE_WKT, GEOARROW_TYPE_WKB, GEOARROW_TYPE_POINT}) {
    WKXTester tester;
    GeoArrowArrayWriter writer;
    ASSERT_EQ(GeoArrowArrayWriterInitFromType(&writer, type), GEOARROW_OK);
    for (int i = 0; i < 4; i++) {
      if (i == 2) {
        ASSERT_EQ(GeoArrowArrayWriterAppendNull(&writer), GEOARROW_OK);
      } else {
        ASSERT_EQ(GeoArrowArrayWriterAppend(
                      &writer, GeoArrowGeometryAsView(&tester.AsGeometry("POINT (1 2)")),
                      nullptr),
                  GEOARROW_OK);
      }
    }
    ArrowArray array;
    ASSERT_EQ(GeoArrowArrayWriterFinish(&writer, &array, nullptr), GEOARROW_OK);
    GeoArrowArrayWriterReset(&writer);
    array.offset = 1;
    array.length = 3;
    GeoArrowArrayReader reader;
    ASSERT_EQ(GeoArrowArrayReaderInitFromType(&reader, type), GEOARROW_OK);
    ASSERT_EQ(GeoArrowArrayReaderSetArray(&reader, &array, nullptr), GEOARROW_OK);
    GeoArrowGeometry saved;
    ASSERT_EQ(GeoArrowGeometryInit(&saved), GEOARROW_OK);
    struct Context {
      int calls = 0;
      int stop_after = 0;
      GeoArrowGeometry* saved;
      GeoArrowError* expected_error;
    };
    GeoArrowError error{};
    Context context{0, 1, &saved, &error};
    auto callback = [](GeoArrowGeometryView geom, void* data, GeoArrowError* error) {
      auto ctx = static_cast<Context*>(data);
      EXPECT_EQ(error, ctx->expected_error);
      ctx->calls++;
      if (ctx->calls == ctx->stop_after) {
        GeoArrowErrorSet(error, "Callback stopped iteration");
        return EAGAIN;
      }
      if (geom.root->geometry_type != GEOARROW_GEOMETRY_TYPE_GEOMETRY) {
        return GeoArrowGeometryDeepCopy(geom, ctx->saved);
      }
      return GEOARROW_OK;
    };
    EXPECT_EQ(GeoArrowArrayReaderVisitGeometry(&reader, 1, 2, callback, &context, &error),
              EAGAIN);
    EXPECT_EQ(context.calls, 1);
    EXPECT_STREQ(error.message, "Callback stopped iteration");
    context.calls = 0;
    context.stop_after = 0;
    EXPECT_EQ(GeoArrowArrayReaderVisitGeometry(&reader, 1, 2, callback, &context, &error),
              GEOARROW_OK);
    EXPECT_EQ(context.calls, 2);
    EXPECT_EQ(GeoArrowArrayReaderVisitGeometry(&reader, 3, 0, nullptr, nullptr, &error),
              GEOARROW_OK);
    for (auto range : {std::pair<int64_t, int64_t>{-1, 1},
                       {0, -1},
                       {2, 2},
                       {4, 0},
                       {1, INT64_MAX},
                       {INT64_MAX, 1}}) {
      EXPECT_EQ(GeoArrowArrayReaderVisitGeometry(&reader, range.first, range.second,
                                                 callback, &context, &error),
                EINVAL);
    }
    EXPECT_EQ(GeoArrowArrayReaderVisitGeometry(&reader, 0, 1, nullptr, nullptr, &error),
              EINVAL);
    EXPECT_EQ(context.calls, 2);
    GeoArrowArrayReaderReset(&reader);
    ArrowArrayRelease(&array);
    EXPECT_EQ(tester.AsWKT(saved), "POINT (1 2)");
    GeoArrowGeometryReset(&saved);
  }
}

TEST(ArrayReaderTest, GeometryCallbackParseError) {
  WKXTester tester;
  for (auto type : {GEOARROW_TYPE_WKT, GEOARROW_TYPE_LARGE_WKT, GEOARROW_TYPE_WKT_VIEW,
                    GEOARROW_TYPE_WKB, GEOARROW_TYPE_LARGE_WKB, GEOARROW_TYPE_WKB_VIEW}) {
    bool is_wkt = type == GEOARROW_TYPE_WKT || type == GEOARROW_TYPE_LARGE_WKT ||
                  type == GEOARROW_TYPE_WKT_VIEW;
    ArrowSchema schema;
    ArrowArray array;
    ASSERT_EQ(GeoArrowSchemaInitExtension(&schema, type), GEOARROW_OK);
    ASSERT_EQ(ArrowArrayInitFromSchema(&array, &schema, nullptr), GEOARROW_OK);
    ASSERT_EQ(ArrowArrayStartAppending(&array), GEOARROW_OK);
    ASSERT_EQ(ArrowArrayAppendNull(&array, 1), GEOARROW_OK);
    ASSERT_EQ(ArrowArrayAppendString(&array, ArrowCharView("bad")), GEOARROW_OK);
    if (is_wkt) {
      ASSERT_EQ(ArrowArrayAppendString(&array, ArrowCharView("POINT (1 2)")),
                GEOARROW_OK);
    } else {
      auto wkb = tester.AsWKB("POINT (1 2)");
      ArrowBufferView bytes;
      bytes.data.as_uint8 = wkb.data();
      bytes.size_bytes = static_cast<int64_t>(wkb.size());
      ASSERT_EQ(ArrowArrayAppendBytes(&array, bytes), GEOARROW_OK);
    }
    ASSERT_EQ(ArrowArrayFinishBuildingDefault(&array, nullptr), GEOARROW_OK);
    GeoArrowArrayReader reader;
    ASSERT_EQ(GeoArrowArrayReaderInitFromType(&reader, type), GEOARROW_OK);
    ASSERT_EQ(GeoArrowArrayReaderSetArray(&reader, &array, nullptr), GEOARROW_OK);
    auto callback = [](GeoArrowGeometryView, void* data, GeoArrowError*) {
      ++*static_cast<int*>(data);
      return GEOARROW_OK;
    };
    int calls = 0;
    GeoArrowError error{};
    EXPECT_EQ(GeoArrowArrayReaderVisitGeometry(&reader, 0, 3, callback, &calls, &error),
              EINVAL);
    EXPECT_EQ(calls, 1);
    EXPECT_NE(error.message[0], '\0');
    // Reuse the same reader after a parser error, with an optional error pointer.
    EXPECT_EQ(GeoArrowArrayReaderVisitGeometry(&reader, 2, 1, callback, &calls, nullptr),
              GEOARROW_OK);
    EXPECT_EQ(calls, 2);
    GeoArrowArrayReaderReset(&reader);
    ArrowArrayRelease(&array);
    ArrowSchemaRelease(&schema);
  }
}
