
#ifndef GEOARROW_H_INCLUDED
#define GEOARROW_H_INCLUDED

#include "geoarrow/geoarrow_type.h"

#ifdef __cplusplus
extern "C" {
#endif

/// \defgroup geoarrow geoarrow C library
///
/// Except where noted, objects are not thread-safe and clients should
/// take care to serialize accesses to methods.
///
/// Because this library is intended to be vendored, it provides full type
/// definitions and encourages clients to stack or statically allocate
/// where convenient.

/// \defgroup geoarrow-utility Utilities and error handling
///
/// The geoarrow C library follows the same error idioms as the nanoarrow C
/// library: GEOARROW_OK is returned on success, and a GeoArrowError is populated
/// with a null-terminated error message otherwise if there is an opportunity to
/// provide one. The provided GeoArrowError can always be NULL if a detailed message
/// is not important to the caller. Pointer output arguments are not modified unless
/// GEOARROW_OK is returned.
///
/// @{

/// \brief Return a version string in the form "major.minor.patch"
const char* GeoArrowVersion(void);

/// \brief Return an integer that can be used to compare versions sequentially
int GeoArrowVersionInt(void);

/// \brief Populate a GeoArrowError using a printf-style format string
GeoArrowErrorCode GeoArrowErrorSet(struct GeoArrowError* error, const char* fmt, ...);

/// \brief Parse a string into a double
/// \param end Set to the first unconsumed byte on success.
GeoArrowErrorCode GeoArrowFromChars(const char* first, const char* last, double* out,
                                    const char** end);

/// \brief Print a double to a buffer
int64_t GeoArrowPrintDouble(double f, uint32_t precision, char* result);

/// @}

/// \defgroup geoarrow-schema Data type creation and inspection
///
/// The ArrowSchema is the ABI-stable way to communicate type information using the
/// Arrow C Data interface. These functions export ArrowSchema objects or parse
/// their content into a more easily inspectable object. All unique memory layouts
/// have a GeoArrowType identifier, most of which can be decomposed into
/// GeoArrowGeometryType, GeoArrowDimensions, and GeoArrowCoordType.
///
/// In addition to memory layout, these functions provide a mechanism to serialize
/// and deserialize Arrow extension type information. The serialization format
/// is a JSON object and three keys are currently encoded: crs_type, crs, and
/// edge_type. The embedded parser is not a complete JSON parser and in some
/// circumstances will accept or transport invalid JSON without erroring.
///
/// Serializing extension type information into an ArrowSchema and parsing an
/// ArrowSchema is expensive and should be avoided where possible.
///
/// @{

/// \brief Initialize an ArrowSchema with a geoarrow storage type
GeoArrowErrorCode GeoArrowSchemaInit(struct ArrowSchema* schema, enum GeoArrowType type);

/// \brief Initialize an ArrowSchema with a geoarrow extension type
GeoArrowErrorCode GeoArrowSchemaInitExtension(struct ArrowSchema* schema,
                                              enum GeoArrowType type);

/// \brief Parse an ArrowSchema extension type into a GeoArrowSchemaView
GeoArrowErrorCode GeoArrowSchemaViewInit(struct GeoArrowSchemaView* schema_view,
                                         const struct ArrowSchema* schema,
                                         struct GeoArrowError* error);

/// \brief Parse an ArrowSchema storage type into a GeoArrowSchemaView
GeoArrowErrorCode GeoArrowSchemaViewInitFromStorage(
    struct GeoArrowSchemaView* schema_view, const struct ArrowSchema* schema,
    struct GeoArrowStringView extension_name, struct GeoArrowError* error);

/// \brief Initialize a GeoArrowSchemaView directly from a GeoArrowType identifier
GeoArrowErrorCode GeoArrowSchemaViewInitFromType(struct GeoArrowSchemaView* schema_view,
                                                 enum GeoArrowType type);

/// \brief Initialize a GeoArrowSchemaView directly from a GeoArrowType identifier
GeoArrowErrorCode GeoArrowMetadataViewInit(struct GeoArrowMetadataView* metadata_view,
                                           struct GeoArrowStringView metadata,
                                           struct GeoArrowError* error);

/// \brief Serialize parsed metadata into JSON
int64_t GeoArrowMetadataSerialize(const struct GeoArrowMetadataView* metadata_view,
                                  char* out, int64_t n);

/// \brief Update extension metadata associated with an existing ArrowSchema
GeoArrowErrorCode GeoArrowSchemaSetMetadata(
    struct ArrowSchema* schema, const struct GeoArrowMetadataView* metadata_view);

/// \brief Update extension metadata associated with an existing ArrowSchema
/// based on the extension metadata of another
GeoArrowErrorCode GeoArrowSchemaSetMetadataFrom(struct ArrowSchema* schema,
                                                const struct ArrowSchema* schema_src);

/// \brief Set a GeoArrowMetadatView with the Crs definition of OGC:CRS84,
/// the most commonly used CRS definition for longitude/latitude.
void GeoArrowMetadataSetLonLat(struct GeoArrowMetadataView* metadata_view);

/// \brief Unescape a coordinate reference system value
///
/// The crs member of the GeoArrowMetadataView is a view into the extension metadata;
/// however, in some cases this will be a quoted string (i.e., `"OGC:CRS84"`) and in
/// others it will be a JSON object (i.e., PROJJSON like
/// `{"some key": "some value", ..}`). When passing this string elsewhere, you will
/// almost always want the quoted value to be unescaped (i.e., the JSON string value),
/// but the JSON object to remain as-is. GeoArrowUnescapeCrs() performs this logic
/// based on the value of the first character.
int64_t GeoArrowUnescapeCrs(struct GeoArrowStringView crs, char* out, int64_t n);

/// @}

/// \defgroup geoarrow-array_view Array inspection
///
/// The GeoArrowArrayView is the primary means by which an ArrowArray of a
/// valid type can be inspected. The GeoArrowArrayView is intended to be
/// initialized once for a given type and re-used for multiple arrays
/// (e.g., in a stream).
///
/// @{

/// \brief Initialize a GeoArrowArrayView from a GeoArrowType identifier
GeoArrowErrorCode GeoArrowArrayViewInitFromType(struct GeoArrowArrayView* array_view,
                                                enum GeoArrowType type);

/// \brief Initialize a GeoArrowArrayView from an ArrowSchema
GeoArrowErrorCode GeoArrowArrayViewInitFromSchema(struct GeoArrowArrayView* array_view,
                                                  const struct ArrowSchema* schema,
                                                  struct GeoArrowError* error);

/// \brief Populate the members of the GeoArrowArrayView from an ArrowArray
GeoArrowErrorCode GeoArrowArrayViewSetArray(struct GeoArrowArrayView* array_view,
                                            const struct ArrowArray* array,
                                            struct GeoArrowError* error);

/// \brief Callback consuming one geometry, with caller-supplied context
///
/// Return GEOARROW_OK to continue, or any other code to stop iteration.
/// The error pointer is the one supplied to the geometry visit function.
typedef GeoArrowErrorCode (*GeoArrowGeometryCallback)(struct GeoArrowGeometryView geom,
                                                      void* private_data,
                                                      struct GeoArrowError* error);

/// \brief View one native array element as a geometry
///
/// The array_view must reference a valid array of points, linestrings, polygons,
/// multipoints, multilinestrings, multipolygons, or XY boxes. Both coordinate layouts
/// and all dimensions of native geometry arrays are supported. Serialized types and
/// boxes with non-XY dimensions return ENOTSUP. An XY box is returned as a polygon, or
/// as two polygons in a multipolygon when xmin > xmax.
/// The index i is relative to the logical array slice and must be in
/// [0, array_view->length[0]); otherwise EINVAL is returned.
///
/// The caller must initialize out with GeoArrowGeometryInit() and eventually call
/// GeoArrowGeometryReset(). Its nodes are replaced on success and their allocation
/// is reused where possible. Coordinate buffers are borrowed from array_view for
/// native geometry arrays and must remain valid while the result is used. Box polygon
/// coordinates are owned by out. Null elements produce one node of type
/// GEOARROW_GEOMETRY_TYPE_GEOMETRY with size zero.
GeoArrowErrorCode GeoArrowArrayViewGetGeometry(const struct GeoArrowArrayView* array_view,
                                               int64_t i, struct GeoArrowGeometry* out);

/// \brief Visit a range of native array elements as geometry views
///
/// Supports the types and null representation of GeoArrowArrayViewGetGeometry().
/// Serialized types and non-XY boxes return ENOTSUP. Offset is relative to the
/// logical array slice. Returns EINVAL for an invalid range, or a NULL scratch or
/// callback with nonzero length. A zero-length range makes no callbacks.
///
/// The caller must initialize scratch with GeoArrowGeometryInit() and eventually
/// call GeoArrowGeometryReset(). Its node and coordinate capacity is reused across
/// elements and calls. Points and linestrings use a stack node and leave scratch
/// unchanged. The callback must not modify array_view, its buffers, or scratch.
///
/// Calls callback once per element, in order. Views and coordinates are only
/// guaranteed valid during the callback; use GeoArrowGeometryDeepCopy() to retain
/// a geometry. Stops immediately on a read or callback error and returns that code.
GeoArrowErrorCode GeoArrowArrayViewVisitGeometry(
    const struct GeoArrowArrayView* array_view, int64_t offset, int64_t length,
    struct GeoArrowGeometry* scratch, GeoArrowGeometryCallback callback,
    void* private_data, struct GeoArrowError* error);

/// @}

/// \defgroup geoarrow-builder Array creation
///
/// The GeoArrowBuilder supports creating GeoArrow-encoded arrays. There are
/// three ways to do so:
///
/// - Build the individual buffers yourself and transfer ownership to the
///   array for each using GeoArrowBuilderSetOwnedBuffer()
/// - Append the appropriate values to each buffer in-place using
///   GeoArrowBuilderAppendBuffer()
/// - Use GeoArrowBuilderInitVisitor() and let the visitor build the buffers
///   for you.
///
/// For all methods you can re-use the builder object for multiple batches
/// and call GeoArrowBuilderFinish() multiple times. You should
/// use the same mechanism for building an array when reusing a builder
/// object.
///
/// The GeoArrowBuilder models GeoArrow arrays as a sequence of buffers numbered
/// from the outer array inwards. The 0th buffer is always the validity buffer
/// and can be omitted for arrays that contain no null features. This is followed
/// by between 0 (point) and 3 (multipolygon) int32 offset buffers and between
/// 1 (interleaved) and 4 (xyzm struct) double buffers representing coordinate
/// values. The GeoArrowBuilder omits validity buffers for inner arrays since
/// the GeoArrow specification states that these arrays must contain zero nulls.
///
/// @{

/// \brief Initialize memory for a GeoArrowBuilder based on a GeoArrowType identifier
GeoArrowErrorCode GeoArrowBuilderInitFromType(struct GeoArrowBuilder* builder,
                                              enum GeoArrowType type);

/// \brief Initialize memory for a GeoArrowBuilder based on an ArrowSchema
GeoArrowErrorCode GeoArrowBuilderInitFromSchema(struct GeoArrowBuilder* builder,
                                                const struct ArrowSchema* schema,
                                                struct GeoArrowError* error);

/// \brief Reserve additional space for a buffer in a GeoArrowBuilder
GeoArrowErrorCode GeoArrowBuilderReserveBuffer(struct GeoArrowBuilder* builder, int64_t i,
                                               int64_t additional_size_bytes);

/// \brief Append data to a buffer in a GeoArrowBuilder without checking if a reserve
/// is needed
static inline void GeoArrowBuilderAppendBufferUnsafe(struct GeoArrowBuilder* builder,
                                                     int64_t i,
                                                     struct GeoArrowBufferView value);

/// \brief Append data to a buffer in a GeoArrowBuilder
static inline GeoArrowErrorCode GeoArrowBuilderAppendBuffer(
    struct GeoArrowBuilder* builder, int64_t i, struct GeoArrowBufferView value);

/// \brief Replace a buffer with one whose lifecycle is externally managed.
GeoArrowErrorCode GeoArrowBuilderSetOwnedBuffer(
    struct GeoArrowBuilder* builder, int64_t i, struct GeoArrowBufferView value,
    void (*custom_free)(uint8_t* ptr, int64_t size, void* private_data),
    void* private_data);

/// \brief Finish an ArrowArray containing the built input
///
/// This function can be called more than once to support multiple batches.
GeoArrowErrorCode GeoArrowBuilderFinish(struct GeoArrowBuilder* builder,
                                        struct ArrowArray* array,
                                        struct GeoArrowError* error);

/// \brief Free resources held by a GeoArrowBuilder
void GeoArrowBuilderReset(struct GeoArrowBuilder* builder);

/// @}

/// \defgroup geoarrow-udf Function implementations
///
/// The GeoArrow C library provides a limited number of function implementations
/// for several low-level ST_ functions. These functions are more database-like
/// than the previous GeoArrowKernel-based framework whose interface did not
/// align well with any existing UDF framework. The implementations provided here
/// may still require some composition at a higher level but are better suited
/// to dropping in to a SedonaDB/DuckDB/Acero-like engine.
///
/// @{

GeoArrowErrorCode GeoArrowScalarUdfFactoryInit(struct GeoArrowScalarUdfFactory* out,
                                               const char* name, const char* options,
                                               struct GeoArrowError* error);

/// @}

/// \defgroup geoarrow-kernels Transform Arrays
///
/// The GeoArrow C library provides limited support for transforming arrays.
/// Notably, it provides support for parsing WKT and WKB into GeoArrow
/// native encoding and serializing GeoArrow arrays to WKT and/or WKB.
///
/// The GeoArrowKernel is a generalization of the compute operations available
/// in this build of the GeoArrow C library. Two types of kernels are implemented:
/// scalar and aggregate. Scalar kernels always output an `ArrowArray` of the same
/// length as the input from `push_batch()` and do not output an `ArrowArray` from
/// `finish()`; aggregate kernels do not output an `ArrowArray` from `push_batch()`
/// and output a single `ArrowArray` from `finish()` with no constraint on the length
/// of the array that is produced. For both kernel types, the `ArrowSchema` of the
/// output is returned by the `start()` method, where `options` (serialized in the
/// same form as the `ArrowSchema` metadata member) can also be passed. Current
/// implementations do not validate options except to the extent needed to avoid
/// a crash.
///
/// This is intended to minimize the number of patterns needed in wrapper code rather than
/// be a perfect abstraction of a compute function. Similarly, these kernels are optimized
/// for type coverage rather than performance.
///
/// - void: Scalar kernel that outputs a null array of the same length as the input
///   for each batch.
/// - void_agg: Aggregate kernel that outputs a null array of length 1 for any number
///   of inputs.
/// - visit_void_agg: Aggregate kernel that visits every coordinate of every feature
///   of the input, outputting a null array of length 1 for any number of inputs.
///   This is useful for validating well-known text and well-known binary as it will
///   error for input that cannot be visited completely.
/// - as_wkt: Scalar kernel that outputs the well-known text version of the input
///   as faithfully as possible (including transferring metadata from the input).
///   Arrays with valid `GeoArrowType`s are supported.
/// - as_wkb: Scalar kernel that outputs the well-known binary version of the input
///   as faithfully as possible (including transferring metadata from the input).
///   Arrays with valid `GeoArrowType`s are supported.
/// - as_geoarrow: Scalar kernel that outputs the GeoArrow version of the input
///   as faithfully as possible (including transferring metadata from the input).
///   Arrays with valid `GeoArrowType`s are supported. The type of the output is
///   controlled by the `type` option, specified as a `GeoArrowType` cast to integer.
/// - format_wkt: A variation on as_wkt that supports options `precision`
///   and `max_element_size_bytes`. This kernel is lazy and does not visit an entire
///   feature beyond that required for `max_element_size_bytes`.
/// - unique_geometry_types_agg: An aggregate kernel that collects unique geometry
///   types in the input. The output is a single int32 array of ISO WKB type codes.
/// - box: A scalar kernel that returns the 2-dimensional bounding box by feature.
///   the output bounding box is represented as a struct array with column order
///   xmin, xmax, ymin, ymax. Null features are recorded as a null item in the
///   output; empty features are recorded as Inf, -Inf, Inf, -Inf.
/// - box_agg: An aggregate kernel that returns the 2-dimensional bounding box
///   containing all features of the input in the same form as the box kernel.
///   the result is always length one and is never null. For the purposes of this
///   kernel, nulls are treated as empty.
///
/// @{

/// \brief Initialize memory for a GeoArrowKernel
///
/// If GEOARROW_OK is returned, the caller is responsible for calling the embedded
/// release callback to free any resources that were allocated.
GeoArrowErrorCode GeoArrowKernelInit(struct GeoArrowKernel* kernel, const char* name,
                                     const char* options);

/// @}

/// \defgroup geoarrow-geometry Zero-copy friendly scalar geometries
///
/// The GeoArrowGeometry, GeoArrowGeometry, and GeoArrowGeometryNode form the
/// basis for iterating over single geometries in the GeoArrow C library. Whereas
/// GeoArrow allows a more efficient implementation of many algorithms by treating
/// Arrays as a whole, sometimes the concept of a scalar is needed to interact
/// with other libraries or reduce the complexity of an operation.
///
/// - A GeoArrowGeometryNode is a view of a coordinate sequence (point, linestring, or
///   polygon ring) or size (with children immediately following in depth-first order).
/// - A GeoArrowGeometry is a view of a contiguous sequence of GeoArrowGeometryNodes,
///   and owns neither the array of nodes nor the underlying coordinates.
/// - A GeoArrowGeometry owns its array of nodes and optionally the underlying
///   coordinates.
///
/// This approach is friendly to iteration over a potentially many items with few
/// if any dynamic allocations.
///
/// @{

/// \brief Initialize geometry for a GeoArrowGeometry
///
/// If GEOARROW_OK is returned, the caller is responsible for calling
/// GeoArrowGeometryReset.
GeoArrowErrorCode GeoArrowGeometryInit(struct GeoArrowGeometry* geom);

/// \brief Free memory associated with a GeoArrowGeometry
void GeoArrowGeometryReset(struct GeoArrowGeometry* geom);

/// \brief Populate the nodes of a GeoArrowGeometry from a GeoArrowGeometryView
///
/// Copies nodes from src into a previously initialized GeoArrowGeometry. On success
/// the destination owns its nodes but not any underlying coordinates.
GeoArrowErrorCode GeoArrowGeometryShallowCopy(struct GeoArrowGeometryView src,
                                              struct GeoArrowGeometry* dst);

/// \brief Populate the coords and nodes of a GeoArrowGeometry from a GeoArrowGeometryView
///
/// Copies nodes and coords from src into a previously initialized GeoArrowGeometry. On
/// success the destination owns its nodes and any underlying coordinates.
/// src must not reference dst's nodes or owned coordinate storage. To copy
/// external coordinates into an existing geometry, use GeoArrowGeometryCopyCoords().
GeoArrowErrorCode GeoArrowGeometryDeepCopy(struct GeoArrowGeometryView src,
                                           struct GeoArrowGeometry* dst);

/// \brief Copy externally owned coordinates into a geometry's internal storage
///
/// Copies coordinates for all sequence nodes, including children, into geom's
/// reusable coordinate buffer and updates their pointers and strides to interleaved
/// doubles. The nodes themselves are reused. Pointers and strides for empty
/// sequences and missing dimensions are preserved; their NaN sentinel storage
/// must remain valid for the lifetime of geom.
///
/// geom must have been initialized with GeoArrowGeometryInit(). All source
/// coordinates must be external to geom's owned coordinate storage, which may be
/// overwritten or reallocated. This is not an idempotent "ensure owned" operation.
GeoArrowErrorCode GeoArrowGeometryCopyCoords(struct GeoArrowGeometry* geom);

/// \brief Populate a GeoArrowGeometry from an XY box
///
/// Replaces the contents of geom with a polygon containing the box bounds. If
/// xmin > xmax, the box is considered to cross the antimeridian and is represented
/// by a multipolygon whose X limits are negative and positive infinity. If
/// ymin > ymax, the result is an empty polygon. The resulting coordinates are owned
/// by geom.
GeoArrowErrorCode GeoArrowGeometrySetBox(struct GeoArrowGeometry* geom, double xmin,
                                         double ymin, double xmax, double ymax);

/// \brief Resize the nodes list
///
/// This can be used to truncate the nodes list to zero before populating
/// its contents with another value. Use GeoArrowGeometryResizeNodesInline()
/// when calling this in a loop.
GeoArrowErrorCode GeoArrowGeometryResizeNodes(struct GeoArrowGeometry* geom,
                                              int64_t size_nodes);

/// \brief Append a node to the nodes list and initialize its contents
///
/// This can be used to truncate the nodes list to zero before populating
/// its contents with another value. Use GeoArrowGeometryAppendNodeInline()
/// when calling this in a loop.
GeoArrowErrorCode GeoArrowGeometryAppendNode(struct GeoArrowGeometry* geom,
                                             struct GeoArrowGeometryNode** out);

/// \brief Validate the node structure of a non-null GeoArrowGeometryView
///
/// Checks geometry types, dimensions, nesting levels, child counts/types, and POINT
/// coordinate counts. Returns EINVAL on invalid structure and optionally sets error.
/// At most 32 levels (including the root) are supported. A view of a subtree may
/// begin at a nonzero level. Empty parts are valid; null parts are not supported. This
/// does not check coordinate values, topology, or buffer extents, and does not impose the
/// 32-bit offset limits of native arrays. The producer must provide accessible memory for
/// all size_nodes nodes; coordinate buffer validity remains the producer's
/// responsibility.
GeoArrowErrorCode GeoArrowGeometryViewValidate(struct GeoArrowGeometryView geom,
                                               struct GeoArrowError* error);

/// \brief Export a GeoArrowGeometryView using a GeoArrowVisitor
GeoArrowErrorCode GeoArrowGeometryViewVisit(struct GeoArrowGeometryView geometry,
                                            struct GeoArrowVisitor* v);

/// \brief Export a GeoArrowGeometry using a GeoArrowVisitor
GeoArrowErrorCode GeoArrowGeometryVisit(const struct GeoArrowGeometry* geom,
                                        struct GeoArrowVisitor* v);

/// \brief Build a GeoArrowGeometry using a visitor
void GeoArrowGeometryInitVisitor(struct GeoArrowGeometry* geom,
                                 struct GeoArrowVisitor* v);

/// @}

/// \defgroup geoarrow-visitor Low-level reader/visitor interfaces
///
/// The GeoArrow specification defines memory layouts for many types.
/// Whereas it is more performant to write dedicated conversions
/// between each source and destination type, the number of conversions
/// required prohibits a compact and maintainable general-purpose
/// library.
///
/// Instead, we define the GeoArrowVisitor and provide a means
/// by which to "visit" each feature in an array of geometries for every
/// supported type. Conversely, we provide a GeoArrowVisitor implementation
/// to create arrays of each supported type upon visitation of an arbitrary
/// source. This design also facilitates reusing the readers and writers
/// provided here by other libraries.
///
/// @{

/// \brief Initialize a GeoArrowVisitor with a visitor that does nothing
void GeoArrowVisitorInitVoid(struct GeoArrowVisitor* v);

/// \brief Visit the features of a native GeoArrowArrayView
///
/// The caller must have initialized the GeoArrowVisitor with the appropriate
/// writer before calling this function. This only works with GeoArrowArrayView
/// instances pointing to native arrays, even though the GeoArrowArrayView can
/// handle other types of arrays. Use the GeoArrowArrayReader for arbitrary input.
GeoArrowErrorCode GeoArrowArrayViewVisitNative(const struct GeoArrowArrayView* array_view,
                                               int64_t offset, int64_t length,
                                               struct GeoArrowVisitor* v);

/// \brief GeoArrow native array writer
///
/// This writer writes the "native" memory layouts (i.e., nested lists of
/// coordinates), either directly from geometry views or through a visitor.
struct GeoArrowNativeWriter {
  /// \brief Implementation-specific details
  void* private_data;
};

/// \brief Initialize the memory of a GeoArrowNativeWriter
///
/// If GEOARROW_OK is returned, the caller is responsible for calling
/// GeoArrowNativeWriterReset().
GeoArrowErrorCode GeoArrowNativeWriterInit(struct GeoArrowNativeWriter* writer,
                                           enum GeoArrowType type);

/// \brief Populate a GeoArrowVisitor pointing to this writer
GeoArrowErrorCode GeoArrowNativeWriterInitVisitor(struct GeoArrowNativeWriter* writer,
                                                  struct GeoArrowVisitor* v);

/// \brief Copy a GeoArrowGeometryView into this writer
///
/// Coordinates may be unaligned or strided doubles in native byte order. Missing
/// output dimensions are filled with NaN; extra input dimensions are discarded.
/// Empty parts are preserved for matching types and supported single/multi
/// conversions. An output POINT accepts only POINT or MULTIPOINT with exactly one
/// point (which may be empty). For other output types, otherwise incompatible
/// geometries with no coordinates become an empty value of the output type.
/// Geometry parts must be non-null; use GeoArrowNativeWriterAppendNull() for a null
/// feature. Input memory must not alias the writer's buffers.
///
/// The input must have valid node structure; call GeoArrowGeometryViewValidate()
/// separately when validation is needed. This function checks output compatibility,
/// native offset limits, and fields used to address memory, but does not perform
/// full structural validation. Detected invalid inputs return EINVAL and overflowing
/// native offsets return EOVERFLOW. Checks and allocation precede appending, so a
/// failed append leaves the previously appended features intact.
GeoArrowErrorCode GeoArrowNativeWriterAppend(struct GeoArrowNativeWriter* writer,
                                             struct GeoArrowGeometryView geom,
                                             struct GeoArrowError* error);

/// \brief Append a null element to this writer
GeoArrowErrorCode GeoArrowNativeWriterAppendNull(struct GeoArrowNativeWriter* writer);

/// \brief Finish an ArrowArray containing elements from the visited input
///
/// This function can be called more than once to support multiple batches.
GeoArrowErrorCode GeoArrowNativeWriterFinish(struct GeoArrowNativeWriter* writer,
                                             struct ArrowArray* array,
                                             struct GeoArrowError* error);

/// \brief Free resources held by a GeoArrowNativeWriter
void GeoArrowNativeWriterReset(struct GeoArrowNativeWriter* writer);

/// \brief Well-known text writer
///
/// Well-known text serialization options can be modified from their defaults
/// using the corresponding setter functions. Setters may be called after
/// GeoArrowWKTWriterInitVisitor() to change the formatting of subsequent
/// elements.
///
/// Note that whether or not GeoArrow was compiled with ryu has a significant
/// impact on the output: notably, ryu is locale-independent and much faster.
/// GeoArrow can fall back on using snprintf(); however, this will result in
/// invalid WKT for locales other than the C locale.
struct GeoArrowWKTWriter {
  /// \brief Implementation-specific details
  void* private_data;
};

/// \brief Initialize the memory of a GeoArrowWKTWriter
///
/// If GEOARROW_OK is returned, the caller is responsible for calling
/// GeoArrowWKTWriterReset().
GeoArrowErrorCode GeoArrowWKTWriterInit(struct GeoArrowWKTWriter* writer);

/// \brief Set the number of digits after the decimal point in WKT output
///
/// Returns EINVAL if precision is outside the range [0, 17]. Unlimited
/// precision is the default. This option may be changed between elements after
/// GeoArrowWKTWriterInitVisitor() has been called.
GeoArrowErrorCode GeoArrowWKTWriterSetPrecision(struct GeoArrowWKTWriter* writer,
                                                int precision);

/// \brief Set round-trip-safe precision in WKT output
///
/// Coordinates are written using enough significant digits that reading the
/// output recovers the identical double value. The representation may use
/// scientific notation for very small or very large values. This option may be
/// changed between elements after GeoArrowWKTWriterInitVisitor() has been called.
GeoArrowErrorCode GeoArrowWKTWriterSetPrecisionUnlimited(
    struct GeoArrowWKTWriter* writer);

/// \brief Set the MULTIPOINT output mode
///
/// Set flat_multipoint to a non-zero value to write MULTIPOINT (0 1, 2 3), or
/// zero to write MULTIPOINT ((0 1), (2 3)). The default is non-zero. This option
/// may be changed between elements after GeoArrowWKTWriterInitVisitor() has been
/// called.
GeoArrowErrorCode GeoArrowWKTWriterSetFlatMultipoint(struct GeoArrowWKTWriter* writer,
                                                     int flat_multipoint);

/// \brief Set the maximum size of each WKT element
///
/// Use -1 for no limit. When the limit is reached or shortly after, the called
/// visitor handler returns EAGAIN, after which it is safe to call feat_end to
/// end the feature. This ensures that a finite amount of input is consumed.
/// Returns EINVAL for values less than -1. This option may be changed between
/// elements after GeoArrowWKTWriterInitVisitor() has been called.
GeoArrowErrorCode GeoArrowWKTWriterSetMaxElementSizeBytes(
    struct GeoArrowWKTWriter* writer, int64_t max_element_size_bytes);

/// \brief Populate a GeoArrowVisitor pointing to this writer
void GeoArrowWKTWriterInitVisitor(struct GeoArrowWKTWriter* writer,
                                  struct GeoArrowVisitor* v);

/// \brief Append a geometry view to this writer
///
/// The geometry is appended using the current writer options. The caller retains
/// ownership of the geometry view and its referenced memory.
GeoArrowErrorCode GeoArrowWKTWriterAppend(struct GeoArrowWKTWriter* writer,
                                          struct GeoArrowGeometryView geom);

/// \brief Append a null element to this writer
GeoArrowErrorCode GeoArrowWKTWriterAppendNull(struct GeoArrowWKTWriter* writer);

/// \brief Return a view of the most recently appended WKT element
///
/// The returned view is owned by the writer and is invalidated by the next call
/// that modifies or resets the writer. Returns EINVAL if no element has been
/// appended or out is NULL. This function is intended for callers that need WKT
/// output without building an ArrowArray.
GeoArrowErrorCode GeoArrowWKTWriterPeek(const struct GeoArrowWKTWriter* writer,
                                        struct GeoArrowStringView* out);

/// \brief Discard the most recently appended WKT element
///
/// This operation retains the writer's allocated memory for reuse. Calling this
/// function when no element has been appended has no effect.
void GeoArrowWKTWriterRewind(struct GeoArrowWKTWriter* writer);

/// \brief Finish an ArrowArray containing elements from the visited input
///
/// This function can be called more than once to support multiple batches.
GeoArrowErrorCode GeoArrowWKTWriterFinish(struct GeoArrowWKTWriter* writer,
                                          struct ArrowArray* array,
                                          struct GeoArrowError* error);

/// \brief Free resources held by a GeoArrowWKTWriter
void GeoArrowWKTWriterReset(struct GeoArrowWKTWriter* writer);

/// \brief Well-known text reader
struct GeoArrowWKTReader {
  void* private_data;
};

/// \brief Initialize the memory of a GeoArrowWKTReader
///
/// If GEOARROW_OK is returned, the caller is responsible for calling
/// GeoArrowWKTReaderReset().
GeoArrowErrorCode GeoArrowWKTReaderInit(struct GeoArrowWKTReader* reader);

/// \brief Visit well-known text
///
/// The caller must have initialized the GeoArrowVisitor with the appropriate
/// writer before calling this function.
GeoArrowErrorCode GeoArrowWKTReaderVisit(struct GeoArrowWKTReader* reader,
                                         struct GeoArrowStringView s,
                                         struct GeoArrowVisitor* v);

/// \brief Free resources held by a GeoArrowWKTReader
void GeoArrowWKTReaderReset(struct GeoArrowWKTReader* reader);

/// \brief ISO well-known binary writer
struct GeoArrowWKBWriter {
  /// \brief Implmentation-specific data
  void* private_data;
};

/// \brief Initialize the memory of a GeoArrowWKBWriter
///
/// If GEOARROW_OK is returned, the caller is responsible for calling
/// GeoArrowWKBWriterReset().
GeoArrowErrorCode GeoArrowWKBWriterInit(struct GeoArrowWKBWriter* writer);

/// \brief Append a null element to this writer
GeoArrowErrorCode GeoArrowWKBWriterAppendNull(struct GeoArrowWKBWriter* writer);

/// \brief Append a GeoArrowGeometryView to this writer
GeoArrowErrorCode GeoArrowWKBWriterAppend(struct GeoArrowWKBWriter* writer,
                                          struct GeoArrowGeometryView geom);

/// \brief Return a view of the most recently appended WKB element
///
/// The returned view is owned by the writer and is invalidated by the next call
/// that modifies or resets the writer. Returns EINVAL if no element has been
/// appended or out is NULL. This function is intended for callers that need WKB
/// output without building an ArrowArray.
GeoArrowErrorCode GeoArrowWKBWriterPeek(const struct GeoArrowWKBWriter* writer,
                                        struct GeoArrowBufferView* out);

/// \brief Discard the most recently appended WKB element
///
/// This operation retains the writer's allocated memory for reuse. Calling this
/// function when no element has been appended has no effect.
void GeoArrowWKBWriterRewind(struct GeoArrowWKBWriter* writer);

/// \brief Populate a GeoArrowVisitor pointing to this writer
void GeoArrowWKBWriterInitVisitor(struct GeoArrowWKBWriter* writer,
                                  struct GeoArrowVisitor* v);

/// \brief Finish an ArrowArray containing elements from the visited input
///
/// This function can be called more than once to support multiple batches.
GeoArrowErrorCode GeoArrowWKBWriterFinish(struct GeoArrowWKBWriter* writer,
                                          struct ArrowArray* array,
                                          struct GeoArrowError* error);

/// \brief Free resources held by a GeoArrowWKBWriter
void GeoArrowWKBWriterReset(struct GeoArrowWKBWriter* writer);

/// \brief Well-known binary (ISO or EWKB) reader
struct GeoArrowWKBReader {
  /// \brief Implmentation-specific data
  void* private_data;
};

/// \brief Initialize the memory of a GeoArrowWKBReader
///
/// If GEOARROW_OK is returned, the caller is responsible for calling
/// GeoArrowWKBReaderReset().
GeoArrowErrorCode GeoArrowWKBReaderInit(struct GeoArrowWKBReader* reader);

/// \brief Visit well-known binary
///
/// The caller must have initialized the GeoArrowVisitor with the appropriate
/// writer before calling this function.
GeoArrowErrorCode GeoArrowWKBReaderVisit(struct GeoArrowWKBReader* reader,
                                         struct GeoArrowBufferView src,
                                         struct GeoArrowVisitor* v);

/// \brief Read well-known binary into a geometry view with native-endian coordinates
///
/// The view is valid until the next read or reset of reader. Coordinate data may
/// reference src, which must remain valid while the view is used. If any coordinate
/// sequence uses non-native byte order, coordinates are copied into reader-owned
/// storage and converted to native byte order.
GeoArrowErrorCode GeoArrowWKBReaderRead(struct GeoArrowWKBReader* reader,
                                        struct GeoArrowBufferView src,
                                        struct GeoArrowGeometryView* out,
                                        struct GeoArrowError* error);

/// \brief Get the EWKB SRID of the last geometry read or visited
///
/// Sets srid_out to the SRID embedded in the outermost geometry or 0 if there was
/// none. SRIDs embedded in child geometries are ignored. Returns EINVAL if the reader
/// has not read a geometry or if the last read failed.
GeoArrowErrorCode GeoArrowWKBReaderReadSRID(struct GeoArrowWKBReader* reader,
                                            uint32_t* srid_out);

/// \brief Free resources held by a GeoArrowWKBWriter
void GeoArrowWKBReaderReset(struct GeoArrowWKBReader* reader);

/// \brief Array reader for any geoarrow extension array
struct GeoArrowArrayReader {
  void* private_data;
};

/// \brief Initialize a GeoArrowArrayReader from a GeoArrowType
///
/// If GEOARROW_OK is returned, the caller is responsible for calling
/// GeoArrowArrayReaderReset().
GeoArrowErrorCode GeoArrowArrayReaderInitFromType(struct GeoArrowArrayReader* reader,
                                                  enum GeoArrowType type);

/// \brief Initialize a GeoArrowArrayReader from an ArrowSchema
///
/// If GEOARROW_OK is returned, the caller is responsible for calling
/// GeoArrowArrayReaderReset().
GeoArrowErrorCode GeoArrowArrayReaderInitFromSchema(struct GeoArrowArrayReader* reader,
                                                    const struct ArrowSchema* schema,
                                                    struct GeoArrowError* error);

/// \brief Set a GeoArrowArray to read
GeoArrowErrorCode GeoArrowArrayReaderSetArray(struct GeoArrowArrayReader* reader,
                                              const struct ArrowArray* array,
                                              struct GeoArrowError* error);

/// \brief Visit a GeoArrowArray
///
/// The caller must have initialized the GeoArrowVisitor with the appropriate
/// writer before calling this function.
GeoArrowErrorCode GeoArrowArrayReaderVisit(struct GeoArrowArrayReader* reader,
                                           int64_t offset, int64_t length,
                                           struct GeoArrowVisitor* v);

/// \brief Visit a range of array elements as geometry views
///
/// Calls callback once per element, in order, including nulls represented by one
/// type-zero node. Offset is relative to the array slice supplied to SetArray().
/// The view and its coordinates are only guaranteed valid during the callback;
/// use GeoArrowGeometryDeepCopy() to retain a geometry. The callback must not
/// use or modify this reader (including SetArray(), VisitGeometry(), or Reset()).
///
/// Stops immediately on a reader or callback error, returning that code without
/// visiting subsequent elements. Returns EINVAL for an invalid range or a NULL
/// callback with nonzero length. A zero-length range makes no callbacks.
/// Reader-owned scratch storage is reused across calls and freed by Reset().
GeoArrowErrorCode GeoArrowArrayReaderVisitGeometry(struct GeoArrowArrayReader* reader,
                                                   int64_t offset, int64_t length,
                                                   GeoArrowGeometryCallback callback,
                                                   void* private_data,
                                                   struct GeoArrowError* error);

/// \brief Get a GeoArrowArrayView
///
/// If there is a GeoArrowArrayView underlying this GeoArrowArrayReader, populates
/// out with the internal pointer. Returns an error code if there is no GeoArrowArrayView
/// corresponding to this array.
GeoArrowErrorCode GeoArrowArrayReaderArrayView(struct GeoArrowArrayReader* reader,
                                               const struct GeoArrowArrayView** out);

/// \brief Free resources held by a GeoArrowArrayReader
void GeoArrowArrayReaderReset(struct GeoArrowArrayReader* reader);

/// \brief Generc GeoArrow array writer
struct GeoArrowArrayWriter {
  void* private_data;
};

/// \brief Initialize the memory of a GeoArrowArrayWriter from a GeoArrowType
///
/// If GEOARROW_OK is returned, the caller is responsible for calling
/// GeoArrowWKTWriterReset().
GeoArrowErrorCode GeoArrowArrayWriterInitFromType(struct GeoArrowArrayWriter* writer,
                                                  enum GeoArrowType type);

/// \brief Initialize the memory of a GeoArrowArrayWriter from an ArrowSchema
///
/// If GEOARROW_OK is returned, the caller is responsible for calling
/// GeoArrowWKTWriterReset().
GeoArrowErrorCode GeoArrowArrayWriterInitFromSchema(struct GeoArrowArrayWriter* writer,
                                                    const struct ArrowSchema* schema);

/// \brief Set the precision to use for array writers writing to WKT
///
/// Returns EINVAL for precision values that are not valid or if the writer
/// is not writing to WKT. This option may be changed between elements after
/// GeoArrowArrayWriterInitVisitor() has been called. Unlimited precision is the
/// default. See GeoArrowWKTWriter for details.
GeoArrowErrorCode GeoArrowArrayWriterSetPrecision(struct GeoArrowArrayWriter* writer,
                                                  int precision);

/// \brief Set round-trip-safe precision for array writers writing to WKT
///
/// Returns EINVAL if the writer is not writing to WKT. See
/// GeoArrowWKTWriterSetPrecisionUnlimited() for details.
GeoArrowErrorCode GeoArrowArrayWriterSetPrecisionUnlimited(
    struct GeoArrowArrayWriter* writer);

/// \brief Set the MULTIPOINT output mode when writing to WKT
///
/// Returns EINVAL if the writer is not writing to WKT. This option may be
/// changed between elements after GeoArrowArrayWriterInitVisitor() has been
/// called. The default value is 1. See GeoArrowWKTWriter for details.
GeoArrowErrorCode GeoArrowArrayWriterSetFlatMultipoint(struct GeoArrowArrayWriter* writer,
                                                       int flat_multipoint);

/// \brief Populate a GeoArrowVisitor pointing to this writer
GeoArrowErrorCode GeoArrowArrayWriterInitVisitor(struct GeoArrowArrayWriter* writer,
                                                 struct GeoArrowVisitor* v);

/// \brief Append one geometry to this writer
///
/// Coordinates are copied before returning. A view containing one node with
/// geometry_type 0 appends a null feature, as supplied to
/// GeoArrowArrayReaderVisitGeometry() callbacks. Other inputs must be valid, nonempty
/// node sequences describing one geometry. Call GeoArrowGeometryViewValidate() first if
/// node structure is not trusted. WKT/WKB view and large-offset output types remain
/// unsupported.
GeoArrowErrorCode GeoArrowArrayWriterAppend(struct GeoArrowArrayWriter* writer,
                                            struct GeoArrowGeometryView geom,
                                            struct GeoArrowError* error);

/// \brief Append one null feature to this writer
GeoArrowErrorCode GeoArrowArrayWriterAppendNull(struct GeoArrowArrayWriter* writer);

/// \brief Finish an ArrowArray containing elements from the visited input
///
/// This function can be called more than once to support multiple batches.
GeoArrowErrorCode GeoArrowArrayWriterFinish(struct GeoArrowArrayWriter* writer,
                                            struct ArrowArray* array,
                                            struct GeoArrowError* error);

/// \brief Free resources held by a GeoArrowArrayWriter
void GeoArrowArrayWriterReset(struct GeoArrowArrayWriter* writer);

/// @}

#ifdef __cplusplus
}
#endif

#include "geoarrow/geoarrow_type_inline.h"

#endif
