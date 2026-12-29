
#include <errno.h>
#include <math.h>

#include "geoarrow/geoarrow.h"
#include "nanoarrow/nanoarrow.h"

struct GeoArrowGeometryPrivate {
  // Note that the GeoArrowGeometry has cached data/size/capacity that needs
  // to be kept in sync
  struct ArrowBuffer nodes;
  struct ArrowBuffer coords;
  // For the builder interface
  int current_level;
};

GeoArrowErrorCode GeoArrowGeometryInit(struct GeoArrowGeometry* geom) {
  struct GeoArrowGeometryPrivate* private_data =
      (struct GeoArrowGeometryPrivate*)ArrowMalloc(
          sizeof(struct GeoArrowGeometryPrivate));
  if (private_data == NULL) {
    return ENOMEM;
  }

  geom->root = NULL;
  geom->size_nodes = 0;
  geom->capacity_nodes = 0;
  ArrowBufferInit(&private_data->nodes);
  ArrowBufferInit(&private_data->coords);
  private_data->current_level = 0;
  geom->private_data = private_data;

  return GEOARROW_OK;
}

GeoArrowErrorCode GeoArrowGeometryShallowCopy(struct GeoArrowGeometryView src,
                                              struct GeoArrowGeometry* dst) {
  GEOARROW_RETURN_NOT_OK(GeoArrowGeometryResizeNodes(dst, src.size_nodes));
  if (src.size_nodes > 0) {
    memcpy(dst->root, src.root, src.size_nodes * sizeof(struct GeoArrowGeometryNode));
  }

  return GEOARROW_OK;
}

void GeoArrowGeometryReset(struct GeoArrowGeometry* geom) {
  struct GeoArrowGeometryPrivate* private_data =
      (struct GeoArrowGeometryPrivate*)geom->private_data;
  ArrowBufferReset(&private_data->coords);
  ArrowBufferReset(&private_data->nodes);
  ArrowFree(geom->private_data);
  geom->private_data = NULL;
}

static inline void GeoArrowGeometrySyncGeomToNodes(struct GeoArrowGeometry* geom) {
  struct GeoArrowGeometryPrivate* private_data =
      (struct GeoArrowGeometryPrivate*)geom->private_data;
  // Inline methods should never modify the capacity or data pointer
  NANOARROW_DCHECK(private_data->nodes.capacity_bytes ==
                   (geom->capacity_nodes * (int64_t)sizeof(struct GeoArrowGeometryNode)));
  NANOARROW_DCHECK(private_data->nodes.data == (uint8_t*)geom->root);

  // But may have updated the size
  private_data->nodes.size_bytes = geom->size_nodes * sizeof(struct GeoArrowGeometryNode);
}

static inline void GeoArrowGeometrySyncNodesToGeom(struct GeoArrowGeometry* geom) {
  struct GeoArrowGeometryPrivate* private_data =
      (struct GeoArrowGeometryPrivate*)geom->private_data;
  geom->root = (struct GeoArrowGeometryNode*)private_data->nodes.data;
  geom->size_nodes = private_data->nodes.size_bytes / sizeof(struct GeoArrowGeometryNode);
  geom->capacity_nodes =
      private_data->nodes.capacity_bytes / sizeof(struct GeoArrowGeometryNode);
}

GeoArrowErrorCode GeoArrowGeometryResizeNodes(struct GeoArrowGeometry* geom,
                                              int64_t size_nodes) {
  struct GeoArrowGeometryPrivate* private_data =
      (struct GeoArrowGeometryPrivate*)geom->private_data;
  GEOARROW_RETURN_NOT_OK(ArrowBufferResize(
      &private_data->nodes, size_nodes * sizeof(struct GeoArrowGeometryNode), 0));
  GeoArrowGeometrySyncNodesToGeom(geom);
  return GEOARROW_OK;
}

GeoArrowErrorCode GeoArrowGeometryAppendNode(struct GeoArrowGeometry* geom,
                                             struct GeoArrowGeometryNode** out) {
  struct GeoArrowGeometryPrivate* private_data =
      (struct GeoArrowGeometryPrivate*)geom->private_data;
  GeoArrowGeometrySyncGeomToNodes(geom);
  GEOARROW_RETURN_NOT_OK(
      ArrowBufferReserve(&private_data->nodes, sizeof(struct GeoArrowGeometryNode)));
  GeoArrowGeometrySyncNodesToGeom(geom);
  return GeoArrowGeometryAppendNodeInline(geom, out);
}

GeoArrowErrorCode GeoArrowGeometryDeepCopy(struct GeoArrowGeometryView src,
                                           struct GeoArrowGeometry* dst) {
  GEOARROW_RETURN_NOT_OK(GeoArrowGeometryShallowCopy(src, dst));
  return GeoArrowGeometryCopyCoords(dst);
}

GeoArrowErrorCode GeoArrowGeometryCopyCoords(struct GeoArrowGeometry* geom) {
  struct GeoArrowGeometryPrivate* private_data =
      (struct GeoArrowGeometryPrivate*)geom->private_data;

  if (geom->size_nodes == 0) {
    return GEOARROW_OK;
  }

  // Calculate the number of coordinate storage bytes required
  int64_t total_bytes_required = 0;
  const struct GeoArrowGeometryNode* src_end = geom->root + geom->size_nodes;
  for (const struct GeoArrowGeometryNode* node = geom->root; node < src_end; ++node) {
    switch (node->geometry_type) {
      case GEOARROW_GEOMETRY_TYPE_POINT:
      case GEOARROW_GEOMETRY_TYPE_LINESTRING:
        total_bytes_required += GeoArrowGeometryNodeWriteSequence(node, NULL, 0);
        break;
      default:
        break;
    }
  }

  // Resize the destination coords array
  GEOARROW_RETURN_NOT_OK(
      ArrowBufferResize(&private_data->coords, total_bytes_required, 0));

  // Copy the data and update the nodes to point to the internal data
  uint8_t* coords_buf = private_data->coords.data;
  int64_t coords_buf_size = private_data->coords.size_bytes;
  int64_t bytes_written;
  int n_values;

  struct GeoArrowGeometryNode* dst_end = geom->root + geom->size_nodes;
  for (struct GeoArrowGeometryNode* node = geom->root; node < dst_end; ++node) {
    switch (node->geometry_type) {
      case GEOARROW_GEOMETRY_TYPE_POINT:
      case GEOARROW_GEOMETRY_TYPE_LINESTRING:
        if (node->size == 0) {
          break;
        }

        n_values = _GeoArrowkNumDimensions[node->dimensions];
        bytes_written =
            GeoArrowGeometryNodeWriteSequence(node, coords_buf, coords_buf_size);
        node->flags &= (uint8_t)~GEOARROW_GEOMETRY_NODE_FLAG_SWAP_ENDIAN;

        for (int j = 0; j < n_values; j++) {
          node->coords[j] = coords_buf + (j * sizeof(double));
          node->coord_stride[j] = n_values * sizeof(double);
        }

        coords_buf += bytes_written;
        coords_buf_size -= bytes_written;
        break;
      default:
        break;
    }
  }

  return GEOARROW_OK;
}

// We define a maximum nesting to simplify collecting sizes based on levels
#define GEOARROW_GEOMETRY_MAX_NESTING 31

static inline GeoArrowErrorCode GeoArrowGeometryReallocCoords(
    struct GeoArrowGeometry* geom, struct ArrowBuffer* new_coords,
    int64_t additional_size_bytes) {
  struct GeoArrowGeometryPrivate* private_data =
      (struct GeoArrowGeometryPrivate*)geom->private_data;

  int64_t new_size_bytes;
  if ((private_data->coords.size_bytes + additional_size_bytes) >
      private_data->coords.size_bytes * 2) {
    new_size_bytes = private_data->coords.size_bytes + additional_size_bytes;
  } else {
    new_size_bytes = private_data->coords.size_bytes * 2;
  }

  GEOARROW_RETURN_NOT_OK(ArrowBufferReserve(new_coords, new_size_bytes));
  GEOARROW_RETURN_NOT_OK(ArrowBufferAppend(new_coords, private_data->coords.data,
                                           private_data->coords.size_bytes));
  struct GeoArrowGeometryNode* node = geom->root;
  for (int64_t i = 0; i < geom->size_nodes; i++) {
    for (int i = 0; i < 4; i++) {
      if (node->coords[i] == _GeoArrowkEmptyPointCoords) {
        continue;
      }

      ptrdiff_t offset = node->coords[i] - private_data->coords.data;
      node->coords[i] = new_coords->data + offset;
    }

    ++node;
  }

  return GEOARROW_OK;
}

static inline GeoArrowErrorCode GeoArrowGeometryReserveCoords(
    struct GeoArrowGeometry* geom, int64_t additional_doubles, double** out) {
  struct GeoArrowGeometryPrivate* private_data =
      (struct GeoArrowGeometryPrivate*)geom->private_data;

  int64_t bytes_required =
      private_data->coords.size_bytes + (additional_doubles * sizeof(double));
  if (bytes_required > private_data->coords.capacity_bytes) {
    struct ArrowBuffer new_coords;
    ArrowBufferInit(&new_coords);
    GeoArrowErrorCode result = GeoArrowGeometryReallocCoords(
        geom, &new_coords, (additional_doubles * sizeof(double)));
    if (result != GEOARROW_OK) {
      ArrowBufferReset(&new_coords);
      return result;
    }

    ArrowBufferReset(&private_data->coords);
    ArrowBufferMove(&new_coords, &private_data->coords);
  }

  *out = (double*)(private_data->coords.data + private_data->coords.size_bytes);
  return GEOARROW_OK;
}

static GeoArrowErrorCode GeoArrowGeometryAppendBoxNode(
    struct GeoArrowGeometry* geom, enum GeoArrowGeometryType geometry_type, uint8_t level,
    uint32_t size, struct GeoArrowGeometryNode** out) {
  GEOARROW_RETURN_NOT_OK(GeoArrowGeometryAppendNodeInline(geom, out));
  (*out)->geometry_type = (uint8_t)geometry_type;
  (*out)->dimensions = GEOARROW_DIMENSIONS_XY;
  (*out)->level = level;
  (*out)->size = size;
  return GEOARROW_OK;
}

static GeoArrowErrorCode GeoArrowGeometryAppendBoxPolygon(struct GeoArrowGeometry* geom,
                                                          uint8_t level, double xmin,
                                                          double ymin, double xmax,
                                                          double ymax, double** coords) {
  struct GeoArrowGeometryNode* node;
  GEOARROW_RETURN_NOT_OK(GeoArrowGeometryAppendBoxNode(
      geom, GEOARROW_GEOMETRY_TYPE_POLYGON, level, 1, &node));
  GEOARROW_RETURN_NOT_OK(GeoArrowGeometryAppendBoxNode(
      geom, GEOARROW_GEOMETRY_TYPE_LINESTRING, level + 1, 5, &node));
  node->flags = GEOARROW_GEOMETRY_NODE_FLAG_SHELL;

  double values[10] = {xmin, ymin, xmax, ymin, xmax, ymax, xmin, ymax, xmin, ymin};
  memcpy(*coords, values, sizeof(values));
  node->coords[0] = (const uint8_t*)*coords;
  node->coords[1] = (const uint8_t*)(*coords + 1);
  node->coord_stride[0] = 2 * sizeof(double);
  node->coord_stride[1] = 2 * sizeof(double);
  *coords += 10;
  return GEOARROW_OK;
}

GeoArrowErrorCode GeoArrowGeometrySetBox(struct GeoArrowGeometry* geom, double xmin,
                                         double ymin, double xmax, double ymax) {
  struct GeoArrowGeometryPrivate* private_data =
      (struct GeoArrowGeometryPrivate*)geom->private_data;
  GEOARROW_RETURN_NOT_OK(GeoArrowGeometryResizeNodesInline(geom, 0));
  GEOARROW_RETURN_NOT_OK(ArrowBufferResize(&private_data->coords, 0, 0));

  struct GeoArrowGeometryNode* node;
  if (ymin > ymax) {
    return GeoArrowGeometryAppendBoxNode(geom, GEOARROW_GEOMETRY_TYPE_POLYGON, 0, 0,
                                         &node);
  }

  int n_polygons = xmin > xmax ? 2 : 1;
  double* coords;
  GEOARROW_RETURN_NOT_OK(GeoArrowGeometryReserveCoords(geom, n_polygons * 10, &coords));

  if (n_polygons == 1) {
    GEOARROW_RETURN_NOT_OK(
        GeoArrowGeometryAppendBoxNode(geom, GEOARROW_GEOMETRY_TYPE_POLYGON, 0, 1, &node));
    GEOARROW_RETURN_NOT_OK(GeoArrowGeometryAppendBoxNode(
        geom, GEOARROW_GEOMETRY_TYPE_LINESTRING, 1, 5, &node));
    node->flags = GEOARROW_GEOMETRY_NODE_FLAG_SHELL;

    double values[10] = {xmin, ymin, xmax, ymin, xmax, ymax, xmin, ymax, xmin, ymin};
    memcpy(coords, values, sizeof(values));
    node->coords[0] = (const uint8_t*)coords;
    node->coords[1] = (const uint8_t*)(coords + 1);
    node->coord_stride[0] = 2 * sizeof(double);
    node->coord_stride[1] = 2 * sizeof(double);
    coords += 10;
  } else {
    GEOARROW_RETURN_NOT_OK(GeoArrowGeometryAppendBoxNode(
        geom, GEOARROW_GEOMETRY_TYPE_MULTIPOLYGON, 0, 2, &node));
    GEOARROW_RETURN_NOT_OK(
        GeoArrowGeometryAppendBoxPolygon(geom, 1, xmin, ymin, INFINITY, ymax, &coords));
    GEOARROW_RETURN_NOT_OK(
        GeoArrowGeometryAppendBoxPolygon(geom, 1, -INFINITY, ymin, xmax, ymax, &coords));
  }

  private_data->coords.size_bytes = n_polygons * 10 * sizeof(double);
  return GEOARROW_OK;
}

static int feat_start_geometry(struct GeoArrowVisitor* v) {
  struct GeoArrowGeometry* geom = (struct GeoArrowGeometry*)v->private_data;
  struct GeoArrowGeometryPrivate* private_data =
      (struct GeoArrowGeometryPrivate*)geom->private_data;

  GEOARROW_RETURN_NOT_OK(GeoArrowGeometryResizeNodes(geom, 0));
  GEOARROW_RETURN_NOT_OK(ArrowBufferResize(&private_data->coords, 0, 0));
  private_data->current_level = 0;
  return GEOARROW_OK;
}

static int null_feat_geometry(struct GeoArrowVisitor* v) {
  struct GeoArrowGeometry* geom = (struct GeoArrowGeometry*)v->private_data;
  struct GeoArrowGeometryNode* node;
  GEOARROW_RETURN_NOT_OK(GeoArrowGeometryAppendNodeInline(geom, &node));
  return GEOARROW_OK;
}

static int geom_start_geometry(struct GeoArrowVisitor* v,
                               enum GeoArrowGeometryType geometry_type,
                               enum GeoArrowDimensions dimensions) {
  struct GeoArrowGeometry* geom = (struct GeoArrowGeometry*)v->private_data;
  struct GeoArrowGeometryPrivate* private_data =
      (struct GeoArrowGeometryPrivate*)geom->private_data;
  struct GeoArrowGeometryNode* node;
  GEOARROW_RETURN_NOT_OK(GeoArrowGeometryAppendNodeInline(geom, &node));
  node->geometry_type = (uint8_t)geometry_type;
  node->dimensions = (uint8_t)dimensions;
  node->level = (uint8_t)private_data->current_level;
  switch (geometry_type) {
    case GEOARROW_GEOMETRY_TYPE_POINT:
    case GEOARROW_GEOMETRY_TYPE_LINESTRING: {
      // Reserve coords and set pointers here, even when we're not sure if
      // there will be any coordinates. This lets us calculate sequences sizes
      // after the fact because we can always use the pointer differences between
      // the start of the x value in one sequence and the start of the x value
      // in the next sequence to calculate sequence size.
      int n_values = _GeoArrowkNumDimensions[dimensions];
      double* coords_start;
      GEOARROW_RETURN_NOT_OK(
          GeoArrowGeometryReserveCoords(geom, n_values, &coords_start));
      for (int i = 0; i < n_values; i++) {
        node->coords[i] = (uint8_t*)(coords_start + i);
        node->coord_stride[i] = n_values * sizeof(double);
      }
      break;
    }
    default:
      break;
  }

  if (private_data->current_level == GEOARROW_GEOMETRY_MAX_NESTING) {
    GeoArrowErrorSet(v->error, "Maximum recursion for GeoArrowGeometry visitor reached");
    return EINVAL;
  }

  private_data->current_level++;
  return GEOARROW_OK;
}

static int ring_start_geometry(struct GeoArrowVisitor* v) {
  struct GeoArrowGeometry* geom = (struct GeoArrowGeometry*)v->private_data;
  if (geom->size_nodes == 0) {
    GeoArrowErrorSet(v->error,
                     "Call to ring_start before geom_start in GeoArrowGeometry visitor");
    return EINVAL;
  }

  struct GeoArrowGeometryNode* last_node = geom->root + geom->size_nodes - 1;
  uint8_t flags = last_node->geometry_type == GEOARROW_GEOMETRY_TYPE_POLYGON
                      ? GEOARROW_GEOMETRY_NODE_FLAG_SHELL
                      : GEOARROW_GEOMETRY_NODE_FLAG_HOLE;
  GEOARROW_RETURN_NOT_OK(
      geom_start_geometry(v, GEOARROW_GEOMETRY_TYPE_LINESTRING, last_node->dimensions));
  geom->root[geom->size_nodes - 1].flags = flags;
  return GEOARROW_OK;
}

static int coords_geometry(struct GeoArrowVisitor* v,
                           const struct GeoArrowCoordView* coords) {
  struct GeoArrowGeometry* geom = (struct GeoArrowGeometry*)v->private_data;
  struct GeoArrowGeometryPrivate* private_data =
      (struct GeoArrowGeometryPrivate*)geom->private_data;

  if (geom->size_nodes == 0) {
    GeoArrowErrorSet(v->error,
                     "Call to coords before geom_start in GeoArrowGeometry visitor");
    return EINVAL;
  }

  double* values;
  GEOARROW_RETURN_NOT_OK(
      GeoArrowGeometryReserveCoords(geom, coords->n_coords * coords->n_values, &values));

  for (int64_t i = 0; i < coords->n_coords; i++) {
    for (int j = 0; j < coords->n_values; j++) {
      *values++ = GEOARROW_COORD_VIEW_VALUE(coords, i, j);
    }
  }

  private_data->coords.size_bytes += coords->n_coords * coords->n_values * sizeof(double);
  return GEOARROW_OK;
}

static int ring_end_geometry(struct GeoArrowVisitor* v) {
  struct GeoArrowGeometry* geom = (struct GeoArrowGeometry*)v->private_data;
  struct GeoArrowGeometryPrivate* private_data =
      (struct GeoArrowGeometryPrivate*)geom->private_data;

  if (private_data->current_level == 0) {
    GeoArrowErrorSet(v->error,
                     "Incorrect nesting in GeoArrowGeometry visitor (level < 0)");
    return EINVAL;
  }

  private_data->current_level--;
  return GEOARROW_OK;
}

static int geom_end_geometry(struct GeoArrowVisitor* v) {
  struct GeoArrowGeometry* geom = (struct GeoArrowGeometry*)v->private_data;
  struct GeoArrowGeometryPrivate* private_data =
      (struct GeoArrowGeometryPrivate*)geom->private_data;

  if (private_data->current_level == 0) {
    GeoArrowErrorSet(v->error,
                     "Incorrect nesting in GeoArrowGeometry visitor (level < 0)");
    return EINVAL;
  }

  private_data->current_level--;
  return GEOARROW_OK;
}

static int feat_end_geometry(struct GeoArrowVisitor* v) {
  struct GeoArrowGeometry* geom = (struct GeoArrowGeometry*)v->private_data;
  struct GeoArrowGeometryPrivate* private_data =
      (struct GeoArrowGeometryPrivate*)geom->private_data;

  if (geom->size_nodes == 0) {
    GeoArrowErrorSet(v->error,
                     "Call to feat_end before geom_start in GeoArrowGeometry visitor");
    return EINVAL;
  }

  if (private_data->coords.size_bytes == 0) {
    // Can happen for empty collections where there was never a sequence
    return GEOARROW_OK;
  }

  // Set sequence lengths by rolling backwards through the sequences. We recorded
  // the start position for each sequence in geom_start, so we can calculate the
  // size based on the distance between the pointers.
  const uint8_t* end = private_data->coords.data + private_data->coords.size_bytes;
  struct GeoArrowGeometryNode* node_begin = geom->root;
  struct GeoArrowGeometryNode* node_end = geom->root + geom->size_nodes;

  uint32_t sizes[GEOARROW_GEOMETRY_MAX_NESTING + 1];
  memset(sizes, 0, sizeof(sizes));
  ptrdiff_t sequence_bytes;
  for (struct GeoArrowGeometryNode* node = (node_end - 1); node >= node_begin; node--) {
    sizes[node->level]++;

    switch (node->geometry_type) {
      case GEOARROW_GEOMETRY_TYPE_POINT:
      case GEOARROW_GEOMETRY_TYPE_LINESTRING:
        sequence_bytes = end - node->coords[0];
        node->size = (uint32_t)(sequence_bytes / node->coord_stride[0]);
        end = node->coords[0];
        break;
      case GEOARROW_GEOMETRY_TYPE_POLYGON:
      case GEOARROW_GEOMETRY_TYPE_MULTIPOINT:
      case GEOARROW_GEOMETRY_TYPE_MULTILINESTRING:
      case GEOARROW_GEOMETRY_TYPE_MULTIPOLYGON:
      case GEOARROW_GEOMETRY_TYPE_GEOMETRYCOLLECTION:
        node->size = sizes[node->level + 1];
        sizes[node->level + 1] = 0;
        break;
      default:
        break;
    }
  }

  return GEOARROW_OK;
}

void GeoArrowGeometryInitVisitor(struct GeoArrowGeometry* geom,
                                 struct GeoArrowVisitor* v) {
  v->feat_start = &feat_start_geometry;
  v->null_feat = &null_feat_geometry;
  v->geom_start = &geom_start_geometry;
  v->ring_start = &ring_start_geometry;
  v->coords = &coords_geometry;
  v->ring_end = &ring_end_geometry;
  v->geom_end = &geom_end_geometry;
  v->feat_end = &feat_end_geometry;
  v->private_data = geom;
}

// This must be divisible by 2, 3, and 4
#define COORD_CACHE_SIZE_ELEMENTS 384

static GeoArrowErrorCode GeoArrowGeometryVisitSequence(
    const struct GeoArrowGeometryNode* node, struct GeoArrowVisitor* v) {
  double coords[COORD_CACHE_SIZE_ELEMENTS];
  struct GeoArrowCoordView coord_view = {{coords, coords + 1, coords + 2, coords + 3},
                                         0,
                                         _GeoArrowkNumDimensions[node->dimensions],
                                         0};
  coord_view.coords_stride = coord_view.n_values;
  int32_t chunk_size = COORD_CACHE_SIZE_ELEMENTS / coord_view.n_values;
  if (node->size <= (uint32_t)chunk_size) {
    coord_view.n_coords = node->size;
    GeoArrowGeometryNodeWriteSequence(node, (uint8_t*)coords, sizeof(coords));
    return v->coords(v, &coord_view);
  }

  // Process full chunks
  int64_t n_coords = node->size;

  struct GeoArrowGeometryNode node_cursor = *node;
  node_cursor.size = chunk_size;

  while (n_coords > chunk_size) {
    GeoArrowGeometryNodeWriteSequence(&node_cursor, (uint8_t*)&coords, sizeof(coords));
    coord_view.n_coords = chunk_size;
    GEOARROW_RETURN_NOT_OK(v->coords(v, &coord_view));
    n_coords -= chunk_size;
    for (int i = 0; i < coord_view.n_values; i++) {
      node_cursor.coords[i] += chunk_size * node_cursor.coord_stride[i];
    }
  }

  // Process the last chunk
  node_cursor.size = (uint32_t)n_coords;
  coord_view.n_coords = n_coords;
  GeoArrowGeometryNodeWriteSequence(&node_cursor, (uint8_t*)&coords, sizeof(coords));
  GEOARROW_RETURN_NOT_OK(v->coords(v, &coord_view));

  return GEOARROW_OK;
}

static GeoArrowErrorCode GeoArrowGeometryVisitNode(
    const struct GeoArrowGeometryNode* node, int64_t* n_nodes,
    struct GeoArrowVisitor* v) {
  if ((*n_nodes)-- <= 0) {
    GeoArrowErrorSet(v->error, "Too few nodes provided to GeoArrowGeometryVisit()");
  }

  GEOARROW_RETURN_NOT_OK(v->geom_start(v, (enum GeoArrowGeometryType)node->geometry_type,
                                       (enum GeoArrowDimensions)node->dimensions));
  switch (node->geometry_type) {
    case GEOARROW_GEOMETRY_TYPE_POINT:
    case GEOARROW_GEOMETRY_TYPE_LINESTRING:
      GEOARROW_RETURN_NOT_OK(GeoArrowGeometryVisitSequence(node, v));
      break;
    case GEOARROW_GEOMETRY_TYPE_POLYGON:
      if (*n_nodes < ((int64_t)node->size)) {
        return EINVAL;
      }

      for (uint32_t i = 0; i < node->size; i++) {
        GEOARROW_RETURN_NOT_OK(v->ring_start(v));
        GEOARROW_RETURN_NOT_OK(GeoArrowGeometryVisitSequence(node + i + 1, v));
        GEOARROW_RETURN_NOT_OK(v->ring_end(v));
      }

      (*n_nodes) -= node->size;
      break;
    case GEOARROW_GEOMETRY_TYPE_MULTIPOINT:
    case GEOARROW_GEOMETRY_TYPE_MULTILINESTRING:
    case GEOARROW_GEOMETRY_TYPE_MULTIPOLYGON:
    case GEOARROW_GEOMETRY_TYPE_GEOMETRYCOLLECTION: {
      const struct GeoArrowGeometryNode* child = node + 1;
      for (uint32_t i = 0; i < node->size; i++) {
        int64_t n_nodes_before_child = *n_nodes;
        GEOARROW_RETURN_NOT_OK(GeoArrowGeometryVisitNode(child, n_nodes, v));
        int64_t nodes_consumed = n_nodes_before_child - *n_nodes;
        child += nodes_consumed;
      }
      break;
    }
    default:
      GeoArrowErrorSet(v->error, "Invalid geometry_type: %d", (int)node->geometry_type);
      return EINVAL;
  }

  GEOARROW_RETURN_NOT_OK(v->geom_end(v));
  return GEOARROW_OK;
}

// Use the same 32-level stack bound as the geometry visitor.
GeoArrowErrorCode GeoArrowGeometryViewValidate(struct GeoArrowGeometryView geom,
                                               struct GeoArrowError* error) {
  if (geom.root == NULL || geom.size_nodes <= 0) {
    GeoArrowErrorSet(error, "Expected a non-empty geometry node view");
    return EINVAL;
  }

  // Points and linestrings need no tree traversal or nesting stack.
  if (geom.size_nodes == 1 &&
      (geom.root->geometry_type == GEOARROW_GEOMETRY_TYPE_POINT ||
       geom.root->geometry_type == GEOARROW_GEOMETRY_TYPE_LINESTRING)) {
    const struct GeoArrowGeometryNode* node = geom.root;
    if (node->dimensions < GEOARROW_DIMENSIONS_XY ||
        node->dimensions > GEOARROW_DIMENSIONS_XYZM ||
        (node->geometry_type == GEOARROW_GEOMETRY_TYPE_POINT && node->size > 1)) {
      GeoArrowErrorSet(error, "Invalid geometry node dimensions or size");
      return EINVAL;
    }
    return GEOARROW_OK;
  }

  int64_t remaining[GEOARROW_GEOMETRY_MAX_NESTING + 1];
  uint8_t expected_type[GEOARROW_GEOMETRY_MAX_NESTING + 1];
  remaining[0] = 1;
  expected_type[0] = GEOARROW_GEOMETRY_TYPE_GEOMETRY;
  int level = 0;
  for (int64_t i = 0; i < geom.size_nodes; i++) {
    const struct GeoArrowGeometryNode* node = geom.root + i;
    while (level > 0 && remaining[level] == 0) {
      level--;
    }
    if (remaining[level] == 0 || node->level != geom.root->level + level ||
        node->geometry_type < GEOARROW_GEOMETRY_TYPE_POINT ||
        node->geometry_type > GEOARROW_GEOMETRY_TYPE_GEOMETRYCOLLECTION ||
        (expected_type[level] != GEOARROW_GEOMETRY_TYPE_GEOMETRY &&
         node->geometry_type != expected_type[level]) ||
        node->dimensions < GEOARROW_DIMENSIONS_XY ||
        node->dimensions > GEOARROW_DIMENSIONS_XYZM ||
        (node->geometry_type == GEOARROW_GEOMETRY_TYPE_POINT && node->size > 1)) {
      GeoArrowErrorSet(error, "Invalid geometry node type, dimensions, or nesting");
      return EINVAL;
    }
    remaining[level]--;
    if (node->geometry_type != GEOARROW_GEOMETRY_TYPE_POINT &&
        node->geometry_type != GEOARROW_GEOMETRY_TYPE_LINESTRING && node->size > 0) {
      if (level == GEOARROW_GEOMETRY_MAX_NESTING ||
          geom.root->level + level == UINT8_MAX) {
        GeoArrowErrorSet(error, "Geometry nesting exceeds the node level limit");
        return EINVAL;
      }
      level++;
      remaining[level] = node->size;
      switch (node->geometry_type) {
        case GEOARROW_GEOMETRY_TYPE_MULTIPOINT:
          expected_type[level] = GEOARROW_GEOMETRY_TYPE_POINT;
          break;
        case GEOARROW_GEOMETRY_TYPE_MULTIPOLYGON:
          expected_type[level] = GEOARROW_GEOMETRY_TYPE_POLYGON;
          break;
        case GEOARROW_GEOMETRY_TYPE_GEOMETRYCOLLECTION:
          expected_type[level] = GEOARROW_GEOMETRY_TYPE_GEOMETRY;
          break;
        default:
          expected_type[level] = GEOARROW_GEOMETRY_TYPE_LINESTRING;
          break;
      }
    }
  }
  while (level > 0 && remaining[level] == 0) {
    level--;
  }
  if (remaining[level] != 0) {
    GeoArrowErrorSet(error, "Geometry is missing child nodes");
    return EINVAL;
  }
  return GEOARROW_OK;
}

GeoArrowErrorCode GeoArrowGeometryViewVisit(struct GeoArrowGeometryView geometry,
                                            struct GeoArrowVisitor* v) {
  int64_t n_nodes = geometry.size_nodes;
  GEOARROW_RETURN_NOT_OK(v->feat_start(v));
  GEOARROW_RETURN_NOT_OK(GeoArrowGeometryVisitNode(geometry.root, &n_nodes, v));
  if (n_nodes != 0) {
    GeoArrowErrorSet(
        v->error, "Too many nodes provided to GeoArrowGeometryVisit() for root geometry");
    return EINVAL;
  }

  GEOARROW_RETURN_NOT_OK(v->feat_end(v));
  return GEOARROW_OK;
}

GeoArrowErrorCode GeoArrowGeometryVisit(const struct GeoArrowGeometry* geometry,
                                        struct GeoArrowVisitor* v) {
  int64_t n_nodes = geometry->size_nodes;
  GEOARROW_RETURN_NOT_OK(v->feat_start(v));
  GEOARROW_RETURN_NOT_OK(GeoArrowGeometryVisitNode(geometry->root, &n_nodes, v));
  if (n_nodes != 0) {
    GeoArrowErrorSet(
        v->error, "Too many nodes provided to GeoArrowGeometryVisit() for root geometry");
    return EINVAL;
  }

  GEOARROW_RETURN_NOT_OK(v->feat_end(v));
  return GEOARROW_OK;
}
