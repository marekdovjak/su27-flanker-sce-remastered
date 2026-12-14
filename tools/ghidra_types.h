/* Types for the Ghidra project of FSIM.LBB, parsed by tools/ghidra_scripts/ApplyNames.java.
   Only what Ghidra's own Windows types do not have. Plain C that Ghidra's parser understands:
   no includes, no macros. */

/* OpenGL 1.1 (the simulator calls OPENGL32.DLL directly in its driver for mode 8). */
typedef unsigned int GLenum;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef signed char GLbyte;
typedef short GLshort;
typedef int GLint;
typedef int GLsizei;
typedef unsigned char GLubyte;
typedef unsigned short GLushort;
typedef unsigned int GLuint;
typedef float GLfloat;
typedef float GLclampf;
typedef double GLdouble;
typedef double GLclampd;
typedef void GLvoid;

/* ---- The 3D scene: poses, transforms, cameras (docs: su27-flanker-c docs/scene-3d.md) ----
   Packed: the game's structures have fields at odd offsets. */
#pragma pack(push, 1)

/* A virtual method as a vtable holds it; its real arguments are in the method's own prototype. */
typedef int Method(void);
/* A function without arguments or result: the hooks the static objects' clean-up calls at exit (g_objectKindsAtExit). */
typedef void VoidFn(void);

/* ---- The small helper objects of the C++ static initialisers (docs su27-flanker-c classes.md) ---- */

/* A static object that keeps a function and calls it at the exit (AtExit_construct 0x450AD0 stores it,
   AtExit_destruct 0x450B00 calls it: MOV EAX,[this]; CALL [EAX] at 0x450B0F); the class name is ours. The one
   instance: 0x51AEA8 (StaticCtor_0051aea8) with FreeDrawPool. 4 bytes: the one dword both methods use (the static
   object's extent in .bss not checked). InitCall (InitCall_construct 0x43D010) has no field: no structure. */
typedef struct AtExit {
  VoidFn *function;          /* +0x00 called at the exit without arguments (FreeDrawPool) */
} AtExit;
/* winmm's joyGetPosEx, found by GetProcAddress (g_joyGetPosEx). */
typedef uint JoyGetPosExFn(uint id, void *info);

typedef struct Vec3s { short x; short y; short z; } Vec3s;
typedef struct Vec3i { int x; int y; int z; } Vec3i;

/* A rotation and a position, 0x1E bytes. axis[k]: where the k-th axis of the inner frame points in
   the outer frame, 0x4000 = 1 (a vertex v goes to axis[0]*v.x + axis[1]*v.y + axis[2]*v.z + pos). */
typedef struct Pose {
  Vec3s axis[3];
  Vec3i pos;
} Pose;

/* The cdecl vertex functions (TransformVertices2/3): vertices through the pose into 4 shorts each
   (x, y, z, outcodes); the result has in AH the outcodes all vertices share. */
typedef int VertexFn(short *out, Pose *pose, short *vertices, int count);

struct Camera;

/* A model's, a tile's or a camera's way into camera space, 0x79 bytes. Made on the stack while
   drawing, linked into its camera (Transform_link) and unlinked when it goes (Transform_unlink). */
typedef struct Transform {
  Pose pose;                 /* +0x00 the model in camera space: axes 0x4000 = 1, pos in world units */
  int projected;             /* +0x1E 1: applied includes the projection to pixels (Transform_projectToPixels) */
  short unknown22;           /* +0x22 copied from the parent transform */
  struct Camera *camera;     /* +0x24 */
  struct Transform *saved;   /* +0x28 the camera's current transform before this one was linked */
  Pose scaled;               /* +0x2C pose times the camera's scale, in units of 2^unit */
  Pose applied;              /* +0x4A what the vertex functions apply: scaled, or projected */
  byte shift;                /* +0x68 the vertices are in units of 2^shift world units */
  byte unit;                 /* +0x69 camera space is in units of 2^unit (shift, more if pos is big) */
  byte extraShift;           /* +0x6A how much eye is shortened further */
  Vec3s eye;                 /* +0x6B the camera's position in the model's frame, 2^(shift+extraShift) */
  VertexFn *vertices2;       /* +0x71 for 2 coordinates per vertex (terrain) */
  VertexFn *vertices3;       /* +0x75 for 3 coordinates per vertex (models) */
} Transform;

/* The view on the screen (made by FUN_00445bd0). */
typedef struct ScreenView {
  short originX;             /* where x = 0 is drawn: left at first, the centre after Camera_prepare */
  short originY;
  short width;
  short height;
  short left;
  short top;
  short right;
  short bottom;
} ScreenView;

/* An entry of a camera's draw list (DrawScene). */
/* ---- The vtables (docs: su27-flanker-c docs/classes.md). One structure per vtable layout, its slots typed with the
   methods' real prototypes (__thiscall from the names file's t lines); a class that adds slots embeds its base's
   vtable first, as MSVC 4.2 lays them out (single inheritance, the vtable pointer at +0). Classes that add no slot
   use their base's layout (all 20-slot simulation classes: SimObjectVtbl). The vtables themselves are the g_vt*
   globals in .rdata (0x45E000..0x45ECD8). ---- */

/* Persistent (0x45E0B8): the root of the classes that can be written to and read from a stream. */
typedef void *Persistent_deletingDestructorFn(void *this, uint flags);  /* the scalar deleting destructor: flags & 1 deletes */
typedef uint Persistent_classIdFn(void *this);
typedef int Persistent_sizeFn(void *this);
typedef void Persistent_writeFn(void *this, struct Stream *stream);
typedef int Persistent_readFn(void *this, struct Stream *stream);
typedef void Persistent_drawFn(void *this);
typedef struct PersistentVtbl {
  Persistent_deletingDestructorFn *deletingDestructor; /* +0x00 */
  Persistent_classIdFn *classId;                       /* +0x04 0x2001.. the scene and the map, 0x3000.. the simulation */
  Persistent_sizeFn *size;                             /* +0x08 */
  Persistent_writeFn *write;                           /* +0x0C */
  Persistent_readFn *read;                             /* +0x10 */
  Persistent_drawFn *draw;                             /* +0x14 put draw items on the current camera's list */
} PersistentVtbl;

/* SimObject (0x45E238) and every class of the simulation below it (20 slots; docs engine.md "The vtable"). */
typedef void SimObject_writeStateFn(struct SimObject *this, struct StateBuffer *buffer);
typedef uint SimObject_readStateFn(struct SimObject *this, struct StateBuffer *buffer);
typedef int SimObject_stepFn(struct SimObject *this);
typedef void SimObject_oldStepFn(struct SimObject *this);
typedef void SimObject_flightModelStepFn(struct SimObject *this);
typedef void SimObject_predictDrawnFn(struct SimObject *this, short ahead);
typedef void SimObject_receiveFn(struct SimObject *this, void *message);
typedef char *SimObject_getNameFn(struct SimObject *this);
typedef void SimObject_drawStateFn(struct SimObject *this, void *item);
typedef struct SimObject *SimObject_radarTargetFn(struct SimObject *this);
typedef void SimObject_writeRecordFn(struct SimObject *this, struct Stream *stream);
typedef struct Vec3s *SimObject_getVelocityFn(struct SimObject *this, struct Vec3s *out);
typedef struct Pose *SimObject_getPoseFn(struct SimObject *this);
typedef struct PoseFine *SimObject_getPoseFineFn(struct SimObject *this);
typedef struct SimObjectVtbl {
  PersistentVtbl base;                                 /* +0x00 */
  SimObject_writeStateFn *writeState;                  /* +0x18 the network state (StateBuffer) by SimObject.changed */
  SimObject_readStateFn *readState;                    /* +0x1C */
  SimObject_stepFn *step;                              /* +0x20 every 1/16 s; not 0: finished, the object is removed */
  SimObject_oldStepFn *oldStep;                        /* +0x24 */
  SimObject_flightModelStepFn *flightModelStep;        /* +0x28 8 times a step (flag 0x4000) */
  SimObject_predictDrawnFn *predictDrawn;              /* +0x2C drawn = pose moved ahead */
  SimObject_receiveFn *receive;                        /* +0x30 a message (radar lock, missile launch, ...) */
  SimObject_getNameFn *getName;                        /* +0x34 */
  SimObject_drawStateFn *drawState;                    /* +0x38 */
  SimObject_radarTargetFn *radarTarget;                /* +0x3C the object its radar guides a missile to */
  SimObject_writeRecordFn *writeRecord;                /* +0x40 the debriefing's record */
  SimObject_getVelocityFn *getVelocity;                /* +0x44 */
  SimObject_getPoseFn *getPose;                        /* +0x48 */
  SimObject_getPoseFineFn *getPoseFine;                /* +0x4C */
} SimObjectVtbl;

/* Event (0x45E298): something the event queue runs at its time (docs mission.md "Events"). */
typedef int Event_runFn(struct Event *this);           /* returns the delay to run again, 0: done */
typedef int Event_recordTypeFn(struct Event *this);
typedef void Event_writeFn(struct Event *this, struct Stream *stream);
typedef struct EventVtbl {
  Event_runFn *run;                                    /* +0x00 */
  Event_recordTypeFn *recordType;                      /* +0x04 the mission's record type */
  Event_writeFn *write;                                /* +0x08 */
} EventVtbl;

/* CockpitItem (0x45E470): an instrument, lamp or text of the cockpit (docs cockpit.md). The vtables of its classes
   are 0x10 bytes apart; the fourth dword is 0. */
typedef int CockpitItem_isVisibleFn(void *this);
typedef void CockpitItem_drawFn(void *this);
typedef void CockpitItem_loadFn(void *this);
typedef struct CockpitItemVtbl {
  CockpitItem_isVisibleFn *isVisible;                  /* +0x00 a view's enter */
  CockpitItem_drawFn *draw;                            /* +0x04 */
  CockpitItem_loadFn *load;                            /* +0x08 */
} CockpitItemVtbl;

/* View (0x45E568), a CockpitItem: the views F1..F11 (docs views.md). Slot 0 enters the view. */
typedef void View_nextFn(void *this);
typedef void View_commandFn(void *this, int key);
typedef void View_leaveFn(void *this);
typedef struct ViewVtbl {
  CockpitItemVtbl base;                                /* +0x00 enter, draw, load */
  View_nextFn *next;                                   /* +0x0C the next object */
  View_commandFn *command;                             /* +0x10 a key */
  View_leaveFn *leave;                                 /* +0x14 */
} ViewVtbl;

/* DrawItem (0x45E058, both slots purecall): an item of a camera's draw list (docs scene-3d.md "The draw list"). */
typedef uint DrawItem_sizeFn(struct DrawItem *this);
typedef void DrawItem_drawFn(struct DrawItem *this);
typedef struct DrawItemVtbl {
  DrawItem_sizeFn *size;                               /* +0x00 its size in bytes (the pool) */
  DrawItem_drawFn *draw;                               /* +0x04 */
} DrawItemVtbl;

/* Camera (0x45E060): one slot, DrawScene. */
typedef void Camera_drawFn(struct Camera *this);
typedef struct CameraVtbl {
  Camera_drawFn *draw;                                 /* +0x00 DrawScene */
} CameraVtbl;

/* Stream (0x45E650, the slots purecall): FileStream and MemoryStream (docs network.md). */
typedef void *Stream_deletingDestructorFn(void *this, uint flags);
typedef int Stream_isOpenFn(void *this);
typedef int Stream_readFn(void *this, void *data, uint size);
typedef int Stream_writeFn(void *this, void *data, uint size);
typedef int Stream_seekFn(void *this, int position);
typedef int Stream_tellFn(void *this);
typedef int Stream_atEndFn(void *this);
typedef struct StreamVtbl {
  Stream_deletingDestructorFn *deletingDestructor;     /* +0x00 */
  Stream_isOpenFn *isOpen;                             /* +0x04 */
  Stream_readFn *read;                                 /* +0x08 */
  Stream_writeFn *write;                               /* +0x0C */
  Stream_seekFn *seek;                                 /* +0x10 */
  Stream_tellFn *tell;                                 /* +0x14 */
  Stream_atEndFn *atEnd;                               /* +0x18 */
} StreamVtbl;

/* NetTransport (0x45EAF0): the UDP or IPX transport of the network game (docs network.md). */
typedef int NetTransport_openFn(struct NetTransport *this, int isHost);
typedef void NetTransport_closeFn(struct NetTransport *this);
typedef int NetTransport_ownPlayerFn(struct NetTransport *this);
typedef int NetTransport_lastSenderFn(struct NetTransport *this);
typedef struct StateBuffer *NetTransport_newPacketFn(struct NetTransport *this);
typedef struct StateBuffer *NetTransport_receiveFn(struct NetTransport *this);
typedef int NetTransport_sendFn(struct NetTransport *this, struct StateBuffer *packet, int to, char reliable);
typedef int NetTransport_unackedCountFn(struct NetTransport *this, int player);
typedef int NetTransport_isActiveFn(struct NetTransport *this, int player);
typedef struct NetTransportVtbl {
  NetTransport_openFn *open;                           /* +0x00 */
  NetTransport_closeFn *close;                         /* +0x04 */
  NetTransport_ownPlayerFn *ownPlayer;                 /* +0x08 */
  NetTransport_lastSenderFn *lastSender;               /* +0x0C */
  NetTransport_newPacketFn *newPacket;                 /* +0x10 */
  NetTransport_receiveFn *receive;                     /* +0x14 */
  NetTransport_sendFn *send;                           /* +0x18 */
  NetTransport_unackedCountFn *unackedCount;           /* +0x1C */
  NetTransport_isActiveFn *isActive;                   /* +0x20 */
} NetTransportVtbl;

/* ---- The root classes and the scene objects (docs: su27-flanker-c classes.md "The tree") ---- */

/* The root of the classes with a stream (vtable 0x45E0B8, g_vtPersistent; slots deletingDestructor, classId, size,
   write, read, draw). No constructor function: every constructor stores g_vtPersistent inline first; the destructor
   Persistent_destruct puts it back. 4 bytes (the map items' own fields start at +4). The map items (TerrainTile,
   CellObjects, TerrainPolygon, TerrainMesh, TerrainPoints) and the map blocks (MapRegion, MapSubBlock) derive from it
   directly (no Object_construct, no refCount). */
typedef struct Persistent {
  struct PersistentVtbl *vtable; /* +0x00 */
} Persistent;

/* An object with references (vtable 0x45E378, g_vtObject; Object_construct 0x419D10, Object_destruct 0x417150), 8 bytes:
   Object_construct writes only +0 and +4. The base of SimObject (which stays flat: its vtable, refCount and next at
   +0, +4, +8 are the same bytes as Object's and SceneObject's, but SimObject_construct never stores g_vtSceneObject:
   a SimObject is not a SceneObject, its +8 is the object list g_objectList) and of SceneObject. */
typedef struct Object {
  Persistent base;           /* +0x00 */
  int refCount;              /* +0x04 0 when made by Object_new (it marks +4 with 0x1C42 before the constructor runs), else 1
                                (a static object, never deleted); ObjectRef_set/_release count it */
} Object;

/* A link of a camera's draw chain (Camera.drawFirst; vtable 0x45E348, g_vtSceneObject), 0xC bytes: Object_new(0xC) in
   Sky_create, Sun_create, CreateClouds and StartupLoad, Sun_size 0xC, g_world and g_terrainObject 0xC apart from the
   next global in .data. No constructor function: the constructors store g_vtSceneObject inline after Object_construct
   and do not set next (Terrain_construct clears it; Sky_create, Sun_create, StartupLoad set it). DrawScene calls slot
   +0x14 (draw) of drawFirst and of every next.
   Its classes add no fields, so they have no structure of their own; their methods take SceneObject *:
   World (0x45EC28, class 0x2001, g_world), Terrain (0x45EB98, 0x2002, g_terrainObject; draw = DrawTerrain),
   Sky (0x45E5F8) and Sun (0x45EC40) on g_skyObjects, CloudLayer (0x45EC10, 0x2009, g_cloudLayer),
   ControlsIndicator (0x45E360). */
typedef struct SceneObject {
  Object base;               /* +0x00 */
  struct SceneObject *next;  /* +0x08 the next link: of a camera's draw chain (g_viewCamera: the cloud layer -> the controls
                                indicator -> g_world), or of g_skyObjects (Sky -> Sun); NULL at the end */
} SceneObject;

typedef struct DrawEntry {
  int item;                  /* +0x00 the DrawItem's offset from g_drawPool */
  int depth;                 /* +0x04 the larger, the farther: drawn first */
} DrawEntry;

/* Something to draw once the whole scene is collected: made in g_drawPool (DrawPool_alloc) by the objects' and
   tiles' draw slots, put on the camera's list by Camera_addDrawItem. vtable: +0 its size in bytes, +4 draw it.
   The base's vtable 0x45E058 has purecall in both; subclasses ControlsIndicatorItem, DotsItem, PolygonItem,
   PointsItem, ImageItem, SmokeItem (docs su27-flanker-c docs/scene-3d.md "The draw list"). */
typedef struct DrawItem {
  struct DrawItemVtbl *vtable; /* +0x00 */
} DrawItem;

/* ---- The draw items (docs su27-flanker-c scene-3d.md "The draw list") ----
   Made in g_drawPool (DrawPool_alloc(n): the constructor runs there, or the maker stores the vtable itself), put on
   the camera's list by Camera_addDrawItem, which commits the size slot's bytes. The sizes below are each class's
   size slot, and the bytes every maker asks DrawPool_alloc for (the maximum for the variable ones).
   ControlsIndicatorItem (vtable 0x45E050, ControlsIndicatorItem_size 4) adds no fields: no structure, its methods
   take DrawItem *. */

/* A point on the screen: pixels from the view centre (x * halfWidth / z), as the clipper and the projection write
   them (PolygonFromVertices, DrawTerrainPolygon: their int *out gets 4 bytes per point). 4 bytes. */
typedef struct ScreenPoint {
  short x;                   /* +0x0 */
  short y;                   /* +0x2 */
} ScreenPoint;

/* One dot of a DotsItem, 6 bytes (DotsItem_draw steps the item 6 bytes a dot). */
typedef struct DotsItemDot {
  short symbol;              /* +0x0 6 - (the vertex's ApproxLength3 >> (transform shift + 10)) (DrawGroundDots); below
                                1: a pixel (driver slot 16), else the symbol g_dotSymbols[symbol & 7] (0x4658A8, driver
                                slot 12) */
  short x;                   /* +0x2 x * halfWidth / z */
  short y;                   /* +0x4 */
} DotsItemDot;

/* The dots on the ground (DotsItem_construct 0x40B140 from DrawGroundDots, vtable 0x45E138), 0x96 bytes (DotsItem_size;
   DrawPool_alloc(0x96)): 6 + 24 dots of 6; DrawGroundDots transforms at most 24 vertices (its buffer: 96 shorts, 4 a
   vertex). The colour (7 or 0) is chosen by the screen's pixel under the first dot (0xDC or 0xE2: 7). */
typedef struct DotsItem {
  DrawItem base;             /* +0x00 */
  short count;               /* +0x04 0 from DotsItem_construct; DrawGroundDots adds one per vertex in view; not put on the
                                list at 0 */
  DotsItemDot dots[24];      /* +0x06 */
} DotsItem;

/* A filled and/or outlined polygon (PolygonItem_construct 0x431D70 from TerrainPolygon_draw; made inline by Trail_draw,
   TerrainMesh_draw and ChaseCamera_reset; vtable 0x45E158). PolygonItem_size: count * (4 + extraPerPoint) + 0xD; every
   maker asks for 0x100D = 0xD + 0x400 points of 4. */
typedef struct PolygonItem {
  DrawItem base;             /* +0x00 */
  byte fillMode;             /* +0x04 SetFillMode; 6: a colour per point (driver slot 11), else driver slot 15; Trail_draw
                                2, TerrainMesh_draw 1, TerrainPolygon_draw the style's */
  byte colour;               /* +0x05 SetColour; 0xFF: not filled (TerrainPolygon_draw's outline-only style) */
  byte colour2;              /* +0x06 SetColour2 */
  byte outlineColour;        /* +0x07 0xFF: no outline; else SetColour(it), then the edges, closed, with driver slot 1
                                (the export shows a second SetColour(0xE) right after it: not looked at) */
  short pattern;             /* +0x08 index into the 8-byte patterns at 0x465EA8 (SetPattern) */
  short count;               /* +0x0A points; 0x400 from the constructor and the inline makers (the room the 0x100D
                                bytes have: guess that the clipper reads it as the limit), then the count the clipper or
                                DrawTerrainPolygon writes (their outCount) */
  byte extraPerPoint;        /* +0x0C bytes per point besides x and y in the size: 0 from every maker; in fill mode 6
                                the point colours follow the points (count bytes at points + count), so 1 there (guess) */
  ScreenPoint points[0x400]; /* +0x0D the out of PolygonFromVertices / DrawTerrainPolygon (int *: 4 bytes a point) */
} PolygonItem;

/* A symbol (or a marker) at each point (PointsItem_construct 0x431DF0 from TerrainPolygon_draw; made inline by
   TerrainPoints_draw; vtable 0x45E160). PointsItem_size: count * 4 + 0xB; both makers ask for 0x100B. */
typedef struct PointsItem {
  DrawItem base;             /* +0x00 */
  byte *symbol;              /* +0x04 driver slot 3 draws it at each point after SetColour(colour); NULL: markers (driver
                                slot 8, colour passed); TerrainPolygon_draw g_dotSymbols[3] (0x465858), TerrainPoints_draw
                                g_dotSymbols[2] (0x465848) or NULL */
  byte colour;               /* +0x08 */
  short count;               /* +0x09 written by DrawTerrainPolygon / DrawTerrainPolygonOf (their outCount) */
  ScreenPoint points[0x400]; /* +0x0B */
} PointsItem;

/* A picture (vtable 0x45E168; made only inline by Sun_draw 0x40C6B0: the sun), 0xC bytes (ImageItem_size,
   DrawPool_alloc(0xC)). */
typedef struct ImageItem {
  DrawItem base;             /* +0x00 */
  byte *image;               /* +0x04 driver slot 20; the sun's picture (*0x4628E8) */
  short x;                   /* +0x08 */
  short y;                   /* +0x0A */
} ImageItem;

/* A far object as one glyph (vtable 0x45E170; made inline by SimObject_draw and CellObjects_draw), 0xD bytes
   (GlyphItem_size, DrawPool_alloc(0xD)). */
typedef struct GlyphItem {
  DrawItem base;             /* +0x00 */
  byte *glyph;               /* +0x04 driver slot 12; both makers g_dotSymbols[4] (0x465868) */
  short x;                   /* +0x08 x * halfWidth / z */
  short y;                   /* +0x0A */
  byte colour;               /* +0x0C SetColour; 8 from both makers */
} GlyphItem;

/* A farther object as one pixel (vtable 0x45E178; made inline by SimObject_draw and CellObjects_draw), 9 bytes
   (PixelItem_size, DrawPool_alloc(9)). */
typedef struct PixelItem {
  DrawItem base;             /* +0x00 */
  byte colour;               /* +0x04 driver slot 16's colour; g_colourBase + 8 (SimObject_draw) */
  short x;                   /* +0x05 */
  short y;                   /* +0x07 */
} PixelItem;

/* A near object's 3D model (vtable 0x45E180; made inline by SimObject_draw and CellObjects_draw, the states filled by
   the object's drawState slot +0x38). ModelItem_size: stateCount * 2 + 0x2A; both makers ask for 0x12A = 0x2A + 0x80
   words. */
typedef struct ModelItem {
  DrawItem base;             /* +0x00 */
  short kind;                /* +0x04 index into g_objectKinds (its shape goes to DrawModel) */
  short clip;                /* +0x06 SphereInView / Camera_sphereInView's result (0 whole in view, 0x1F needs clipping);
                                ModelItem_draw puts it into its Transform's unknown22 */
  short lodDistance;         /* +0x08 (distance - distance / 4) << (option byte 0x47BAB0 & 0x1F); ModelItem_draw puts it
                                into 0x465E10 (with 0x465E14 = 1) for DrawModel (guess: its level of detail) */
  Pose pose;                 /* +0x0A the model in camera space: Pose_compose (SimObject_draw) or the cell's axes and
                                Pose_toWorld (CellObjects_draw); Effect_drawState scales the axes */
  short stateCount;          /* +0x28 the state words that follow: 0 from the makers and SimObject_drawState (DrawModel then
                                gets NULL), 2 Effect, 3 DroppedStore, 4 EjectionSeat, 0x1C Aircraft (read; was called
                                "variant" in the names file) */
  short states[0x80];        /* +0x2A to DrawModel as its colours/states (byte *) when stateCount is not 0 */
} ModelItem;

/* A puff of smoke (SmokeItem_construct 0x455470 from SmokePlume_draw, vtable 0x45ECA8), 0xE bytes (SmokeItem_size,
   DrawPool_alloc(0xE)). SmokeItem_draw: an octagon scaled by size around (x, y) (ViewCentre_push), with
   g_driverFlags 0x10. The names from SmokeItem_draw (read); the constructor's parameters were a, b, size, c, d. */
typedef struct SmokeItem {
  DrawItem base;             /* +0x00 */
  short x;                   /* +0x04 the view centre for the puff (the projected point's x) */
  short y;                   /* +0x06 */
  short size;                /* +0x08 at most 0x21C (SmokeItem_draw clamps it) */
  short pattern;             /* +0x0A index into the 8-byte patterns at 0x465EA8; SmokePlume_draw (bits & 0xC) + 2 */
  short colours;             /* +0x0C low nibble SetColour; high nibble: 0 fill mode 2, else SetColour2(it) and mode 1 */
} SmokeItem;

/* The view centre and clipping rectangle saved by ClipState_push and put back by ClipState_pop. */
typedef struct ClipState {
  short centreX;             /* +0x00 g_viewCentreX */
  short centreY;             /* +0x02 */
  short clip[4];             /* +0x04 g_clipRect */
  int visible;               /* +0x0C what driver slot 13 returned for the new rectangle */
} ClipState;

/* A camera: a C++ object (vtable 0x45E060, its first method DrawScene), at least 0x105 bytes. */
typedef struct Camera {
  struct CameraVtbl *vtable; /* +0x00 */
  ScreenView view;           /* +0x04 */
  short flags;              /* +0x14 1: flattened is made from sunDir (DrawScene) */
  short unknown16;           /* +0x16 */
  short distanceShift;       /* +0x18 5 */
  Vec3s scale;               /* +0x1A of camera space, 0x4000 = 1: in view where |x| <= z, |y| <= z */
  short halfWidth;           /* +0x20 pixels from the centre to where x = z */
  short halfHeight;          /* +0x22 */
  Transform *current;        /* +0x24 the transform being drawn with (a stack through Transform.saved) */
  Transform own;             /* +0x28 world to camera, from pose (Pose_inverse) */
  Pose pose;                 /* +0xA1 the camera in the world: axes and position */
  Pose flattened;            /* +0xBF own.pose sheared along sunDir onto y = 0 (flags & 1); guess: for the shadows */
  int unknownDD;             /* +0xDD */
  short viewLeft;            /* +0xE1 the corners of the view at the distance viewDistance: */
  short viewTop;             /* +0xE3   -10000, -7500, 10000, 7500 at 17320 (60 degrees across) */
  short viewRight;           /* +0xE5 */
  short viewBottom;          /* +0xE7 */
  short viewDistance;        /* +0xE9 */
  short sunLight;            /* +0xEB by the time of day (UpdateSun writes g_viewCamera's, was the global g_sunLight 0x51AFBB);
                                not 0: infrared missiles can go for the sun (guess) */
  short unknownED;           /* +0xED */
  Vec3s sunDirCamera;        /* +0xEF sunDir in camera space (DrawScene: Axes_toWorld with own's axes) */
  Vec3s sunDir;              /* +0xF5 towards the sun, y up (UpdateSun; was the global g_sunDir 0x51AFC5); flags & 1: own.pose is
                                sheared along it onto y = 0 into flattened (guess: the shadows) */
  struct SceneObject *drawFirst; /* +0xFB DrawScene calls slot +0x14 (draw) of it and of every next (+0x08); StartupLoad sets
                                g_viewCamera's (the cloud layer -> the ControlsIndicator -> g_world), Init_00483104 the radar
                                screen camera's (g_terrainObject alone) */
  DrawEntry *drawList;       /* +0xFF the list DrawScene fills (2000 entries on its stack), then walks; NULL outside DrawScene */
  short drawCount;           /* +0x103 */
} Camera;

/* ---- The views (F1..F11): docs su27-flanker-c docs/views.md ---- */

/* A view (View_construct 0x4239F0, vtable 0x45E568; derived from the cockpit items' 4-byte root): 4 bytes. CockpitView
   (vtable 0x45EB18, g_cockpitView 0x51AE94) adds no field: g_terrainObject follows at 0x51AE98, so it uses View. */
typedef struct View {
  struct ViewVtbl *vtable;   /* +0x00 enter, draw, load, next, command(key), leave */
} View;

/* The map (F10; MapView_construct 0x4212B0, vtable 0x45E550, g_mapView 0x484E20), 0x4B03E bytes: the highest field
   +0x4B03C is a short, and g_clockView follows at 0x4CFE60 (0x4CFE5E rounded up to 4). */
typedef struct MapView {
  View base;                 /* +0x00 */
  Pose camera;               /* +0x04 axis[0] the camera's forward (0, -0x4000, 0: straight down), axis[1] (0x4000, 0, 0), axis[2]
                                their cross (Cross14_copy); pos x, height, z: 0xEE096, 0x4F5857, 0x14BD67 at first and with
                                numpad 5; the keys move x (8/2), z (4/6) and the height (* and /) (MapView_command) */
  byte unknown22[4];         /* +0x22 */
  byte sideColours[5];       /* +0x26 the colour of each side's symbols (7, 0xD, 0xE, 0xC, 3); LoadSettings reads them from
                                su27.ini (the low nibble of 5 bytes) */
  byte background[0x4B000];  /* +0x2B 640 x 480: the picture from above, recorded into it by the driver's beginRecord/endRecord
                                (slots 19, 21) while flags & 2, else replayed by callStatic (slot 4) */
  byte flags;                /* +0x4B02B 1 shown, 2 redraw the background, 4 an object picked, 8 a click pending, 0x10 the picked
                                object is on the screen, 0x20 show everything (MapView_showAll) */
  int clickX;                /* +0x4B02C the click (MapView_click; GetCursorPos writes clickX, clickY as a POINT) */
  int clickY;                /* +0x4B030 */
  int pickedX;               /* +0x4B034 the picked object's place on the screen: its label's leader line */
  int pickedY;               /* +0x4B038 */
  short pickedId;            /* +0x4B03C the picked object's id (SimObject_id); ObjectView_enter starts at it while flags & 4 */
} MapView;

/* F11 (ClockView_construct 0x4458D0, vtable 0x45E8A8, g_clockView 0x4CFE60): the day and the time in big digits over a
   picture; entering it speeds the time up (FastTime_on). 0x4B004 bytes (guess: from the extent, g_chaseView follows at
   0x51AE68, 0x4B008 later, and the buffer is used like MapView's 640 x 480 background). */
typedef struct ClockView {
  View base;                 /* +0x00 */
  byte picture[0x4B000];     /* +0x04 (guess for the size: 640 x 480) given to the driver's helper8C (slot 9) and helperC0 (slot 22,
                                with 0x10D, 0xCC) by ClockView_enter, replayed by callStatic (slot 4) every frame (ClockView_draw) */
} ClockView;

/* A view that follows an object (ObjectView_construct 0x44C270, vtable 0x45EB48), 0x12 bytes; a CockpitItem by
   its vtable (slots: +0 enter, +4 draw the frame, +8 load, +0xC the next object, +0x10 command, +0x14 leave). */
typedef struct ObjectView {
  View base;                 /* +0x00 a View (vtable 0x45EB48; ExternalView 0x45EB30, ChaseView 0x45EB60) */
  ushort mustHave;           /* +0x04 SimObject.flags an object must have; bit 0x100 (not a flag): follow the weapons it fires (g_viewObject, g_viewWeapon) */
  ushort mustNot;            /* +0x06 flags it must not have */
  ObjectRef object;          /* +0x08 the object looked at */
  short distance;            /* +0x0C 0x40 at first: the camera's distance in multiples of the kind's radius (ChaseView: clamped 0x28..0x100) */
  short heading;             /* +0x0E the camera's angle around the object (ExternalView 0xFAAB at first) */
  short pitch;               /* +0x10 (ExternalView 0x1C7 at first) */
} ObjectView;

/* The tower view (TowerView_construct 0x42CC70, vtable 0x45E5E0), 0x16 bytes. */
typedef struct TowerView {
  View base;                 /* +0x00 a View (vtable 0x45E5E0) */
  ObjectRef unused;          /* +0x04 cleared by the constructor */
  Vec3i pos;                 /* +0x08 the camera: the top of the nearest tower (kind flag 0x20), else a point by the subject */
  short zoom;                /* +0x14 -1 at first: the camera sits at 1/2^zoom of the way, while farther than 0x500 */
} TowerView;

/* ---- The mission: events, flight groups, aircraft types (docs: su27-flanker-c docs/engine.md) ---- */

/* Something that happens at a time (vtable slot 0: do it, return the delay until next time or 0 to
   be deleted). g_events is the list, sorted by due; Event_schedule puts one in, RunEvents runs them. */
typedef struct Event {
  struct EventVtbl *vtable; /* +0x00 */
  struct Event *next;        /* +0x04 */
  uint due;                  /* +0x08 g_simClock when it is due */
} Event;

/* Record 8 of the mission (FailureEvent_read 0x4293A0, vtable 0x45E5A0), 0x12 bytes: failures of the player's
   aircraft at a time. When it runs, PlayerAircraft_fail(&g_playerAircraft, failures). */
typedef struct FailureEvent {
  Event base;                /* +0x00 */
  ushort failures;           /* +0x0C bits of g_failures (see docs mission.md) */
  uint delay;                /* +0x0E 1/16 s steps still to wait (it runs in pieces of 0x4000). The file has an exact time (4 bytes)
                                and a TBF (4 bytes, read into delay): without an exact time the delay is random up to TBF,
                                in steps of 0x100 (16 s) */
} FailureEvent;

/* A point of a route, 0x12 bytes. */
typedef struct Waypoint {
  Vec3i pos;                 /* +0x00 world units */
  short speed;               /* +0x0C becomes SimObject.speed */
  short kind;                /* +0x0E 0, 1, 2, 9 seen */
  ushort unknown10;          /* +0x10 the first point: how many aircraft the group has */
} Waypoint;

/* A flight group as the mission file has it, 0x44 bytes (read by FlightGroup_read: 0x14 bytes, then
   extraCount ints). */
typedef struct FlightGroupRecord {
  byte flags;                /* +0x00 0x40: by chance: 1 in 8 it does not come, start delay and skills random */
  byte number;               /* +0x01 given while spawning (a running counter, 4 bits) */
  byte side;                 /* +0x02 0..4, becomes SimObject.side */
  byte type;                 /* +0x03 0..0x27: below 14 an index into g_aircraftTypes, else another kind */
  byte countMinus1;          /* +0x04 aircraft in the group - 1 */
  byte task;                 /* +0x05 bit number; 4 makes a group of at most 2 with a route of its own */
  byte waypoints;            /* +0x06 points of its route (at most 0x20) */
  byte extraCount;           /* +0x07 ints in extra (at most 12) */
  byte pilots[8];            /* +0x08 per aircraft: 4 the player, 5 another player (guess), else a skill (clamped) */
  int startTime;             /* +0x10 delay before it appears, g_simClock units (0: at once) */
  uint extra[12];            /* +0x14 */
} FlightGroupRecord;

/* A flight group of the running mission (vtable 0x45E5B0, its event slot FlightGroup_spawn), 0x1A bytes. */
typedef struct FlightGroup {
  Event base;                /* +0x00 */
  FlightGroupRecord *record; /* +0x0C */
  Waypoint *route;           /* +0x10 record->waypoints points */
  short leaderId;            /* +0x14 id of the aircraft the next one follows */
  byte left;                 /* +0x16 aircraft still to make */
  byte index;                /* +0x17 which aircraft comes next (indexes record->pilots) */
  short waypoint;            /* +0x18 where on the route they start */
} FlightGroup;

/* An entry of g_aircraftTypes (0x4663E0, 14 of them, static data), 0x63 bytes. */
typedef struct AircraftType {
  uint kind;                 /* +0x00 becomes SimObject.kind */
  uint flags;                /* +0x04 0x100: made as a group, each following the one before */
  char name[8];              /* +0x08 "Su-27", "MiG-29", "F-16", ... */
  byte unknown10[0x3];       /* +0x10 */
  int turnFactor;            /* +0x13 8192 fighters, 24576 heavy: the turn's radius grows with it and the speed squared */
  int unknown17;             /* +0x17 */
  int climbSin;              /* +0x1B 7372 (Su-27): the climb after take-off (guess) */
  int unknown1F;             /* +0x1F */
  int rotateSpeed;           /* +0x23 0.5 m/s (Su-27 122): the nose comes up at this speed on the take-off */
  int lowSpeed;              /* +0x27 130: near the ground the least speed is the smaller of this and rotateSpeed (landing? guess) */
  int unknown2B;             /* +0x2B */
  int unknown2F;             /* +0x2F */
  int rotateAlpha;           /* +0x33 500: AiAircraft.trimAlpha while it rotates */
  int climbBoost;            /* +0x37 12 fighters, 4 heavy: added (/2) to the climb with afterburner */
  int groundHeight;          /* +0x3B world units: pos.y standing on the ground (Su-27 162 = 5 m, Tu-95 256) */
  int unknown3F;             /* +0x3F 2250 Su-27, 2625 MiG-31, 1500 Su-25 */
  int minSpeed;              /* +0x43 the least speed above 512 m (Su-27 160 = 80 m/s) */
  int pitchRate;             /* +0x47 AiAircraft.pitchLimitBase comes from it (Su-27 307, heavy 102) */
  int cornerSpeed;           /* +0x4B 340 = 170 m/s: the pitch limit is the largest at this speed (+ 0xC << skillShift) */
  int unknown4F;             /* +0x4F 9600; A-50 320000 */
  int fuel;                  /* +0x53 seconds: AiAircraft.fuel (Su-27 7200, MiG-29 3600, Tu-95 10800) */
  void *table57;             /* +0x57 pointers into .data */
  void *table5B;             /* +0x5B */
  void *table5F;             /* +0x5F */
} AircraftType;

/* An item of the cockpit (instrument, lamp, HUD, the picture), 0x10 bytes; static objects 0x480EA8..0x481930.
   vtable: +0 isVisible, +4 draw, +8 load, +0xC 0. */
typedef struct CockpitItem {
  struct CockpitItemVtbl *vtable; /* +0x00 */
  short x;                   /* +0x04 the centre on the 640-wide cockpit picture */
  short y;                   /* +0x06 */
  short box[4];              /* +0x08 left, top, right, bottom around it: CockpitItem_inView */
} CockpitItem;

/* One lamp of a Lamps item: a rectangle on the cockpit picture (y beyond 480 is the lower panel), filled while its bit
   is set (Lamp_draw 0x440930, g_fillMode 3). 10 bytes. */
typedef struct Lamp {
  byte edgeColour;           /* +0x00 g_colour2 (+ g_colourBase); a lamp with both colours equal is never drawn */
  byte colour;               /* +0x01 g_colour: 10 green (seen in the game), 12 red, 14 yellow (EGA order: guess) */
  short x1;                  /* +0x02 */
  short y1;                  /* +0x04 */
  short x2;                  /* +0x06 */
  short y2;                  /* +0x08 */
} Lamp;

/* A row of lamps (vtable 0x45E390, Lamps_draw 0x4409A0): lamps[n] lights while bit n of *word & mask is set.
   8 static objects (g_lamps*), made by the static initialisers 0x41AFB0..0x41B170. */
typedef struct Lamps {
  struct CockpitItemVtbl *vtable; /* +0x00 */
  ushort *word;              /* +0x04 the word it shows (the low 16 bits) */
  ushort mask;               /* +0x08 the bits that have a lamp: one Lamp per bit up to the highest */
  ushort shown[2];           /* +0x0A the bits shown, one per screen buffer (Lamps_isVisible, 0x4654F8 & 1) */
  Lamp *lamps;               /* +0x0E */
} Lamps;

/* One file in a library (*.LBB, "BSGLIB"), 0x18 bytes; the directory is sorted by name. */
typedef struct LibraryEntry {
  char name[14];             /* +0x00 lower case */
  ushort checkedSize;        /* +0x0E the bytes the CRC covers */
  ushort size;               /* +0x10 */
  ushort crc;                /* +0x12 CRC-16 (poly 0x1021, from 0) of the data: Checksum16 */
  int offset;                /* +0x14 in the library file */
} LibraryEntry;

/* An open library (*.LBB): map.lbb and fs.lbb in g_libraries, shplib.lbb on its own; 0x26 bytes. The file: a
   12-byte head ("BSGLIB", version "1.00"/"2.00", ushort count) and the directory, both XORed with g_crcTable
   (LibraryXor), then the files (XORed too only in version 1.00). */
typedef struct Library {
  int encrypted;             /* +0x00 version "1.00" */
  struct Stream *stream;     /* +0x04 the open file: FileStream_open(path, 1) in Library_open (a FileStream); NULL when
                                closed (its deleting destructor in Library_close); +8 read, +0x10 seek */
  ushort count;              /* +0x08 entries */
  LibraryEntry current;      /* +0x0A the last one found (Library_find) */
  LibraryEntry *directory;   /* +0x22 read on the first find */
} Library;

/* Writes the label of a HUD tape for a value into out and returns its length. */
typedef int LabelFn(char *out, int value);

/* A tape on the HUD (the heading tape, hsu27hud.dat byte 0x46), 0x24 bytes. Glyph offsets count from g_glyphBase. */
typedef struct HudTape {
  short clip[4];             /* +0x00 left, top, right, bottom */
  short mul;                 /* +0x08 value * mul / div first (heading: -3600 / 0x4000, tenths of a degree) */
  short div;                 /* +0x0A */
  short step;                /* +0x0C a label every step */
  short min;                 /* +0x0E */
  short max;                 /* +0x10 */
  ushort glyph;              /* +0x12 drawn at the centre */
  ushort ticks;              /* +0x14 the ticks' glyph, moved by the value */
  short pixelsPerStep;       /* +0x16 */
  short labelsBefore;        /* +0x18 */
  short labelsAfter;         /* +0x1A */
  short labelX;              /* +0x1C */
  short labelY;              /* +0x1E */
  LabelFn *label;            /* +0x20 Hud_headingLabel, set by Hud_load (the file has 0) */
} HudTape;

/* A scale on the HUD (hsu27hud.dat), 8 bytes: a mark is drawn at y + (value - min) * length / (max - min). */
typedef struct HudScale {
  short min;                 /* +0x00 */
  short max;                 /* +0x02 */
  short length;              /* +0x04 pixels (negative: upwards) */
  ushort glyph;              /* +0x06 the scale itself (Scale_drawBar) */
} HudScale;

/* Writes a text item's text into out and returns its length. */
typedef int TextFn(char *out);

/* A text on the cockpit (vtable 0x45E440, TextItem_draw 0x44C470), 0xF bytes: 3 objects, the Mach window of the
   airspeed dial, the decoys left and the range beside the fuel gauge. */
typedef struct TextItem {
  struct CockpitItemVtbl *vtable; /* +0x00 */
  short x;                   /* +0x04 the text's top left (in a dial: from its centre) */
  short y;                   /* +0x06 */
  TextFn *text;              /* +0x08 */
  byte colour;               /* +0x0C a pair at 0x462DB0: the text's colour, the background's (the old text is wiped first) */
  short length;              /* +0x0D the last text's length, 8 pixels a letter (TextItem_isVisible sets 0) */
} TextItem;

/* The player's decoys (g_decoys, 0x463850), 0x14 bytes: key Q drops one (DropDecoys) every 2 s while count lasts. */
typedef struct Decoys {
  int unknown0;              /* +0x00 */
  int unknown4;              /* +0x04 */
  int nextClock;             /* +0x08 g_simClock + 0x20 after a drop */
  int count;                 /* +0x0C left: the "32" beside the fuel gauge; the failure bit 0x200 sets 0 */
  int capacity;              /* +0x10 */
} Decoys;

/* How a needle is drawn (DrawNeedle 0x454630, a __thiscall method of this member; Needle_setShape 0x424BD0 fills it),
   0xB bytes: a member of Needle (+4) and twice of Altimeter (+0x18, +0x23). */
typedef struct NeedleShape {
  short dx;                  /* +0x00 the needle's centre from the current view centre (the dial's) */
  short dy;                  /* +0x02 */
  short length;              /* +0x04 the tip's distance from the centre */
  short start;               /* +0x06 the line starts this far out along the needle (0: at the centre); was "tail" */
  short width;               /* +0x08 Sw_thickLine's width */
  byte colour;               /* +0x0A a pair of g_instrumentColours (DrawNeedle: g_colour = [colour * 2] + g_colourBase) */
} NeedleShape;

/* A needle of a dial (vtable 0x45E3D0), drawn at the dial's centre. */
typedef struct Needle {
  struct CockpitItemVtbl *vtable; /* +0x00 0x45E3D0 (Needle_construct: CockpitItem_construct first) */
  NeedleShape shape;         /* +0x04 */
  int *value;                /* +0x0F what it shows */
  short count;               /* +0x13 points in table */
  short *table;              /* +0x15 pairs value, angle (0x4000 = a turn): TableLookup */
  short modulo;              /* +0x19 instead of the table: value % modulo is a full turn */
  short shift;               /* +0x1B value >> shift first (else the low short) */
} Needle;

/* An instrument (vtable 0x45E3C0; the name is a guess): the base of the ADI, the dials, the HSI, the frame, the altimeter
   and the variometer, which share its isVisible CockpitItem_isVisible2 (inView != 0). Built inline by their static
   constructors; only StaticCtor_g_adi still stores 0x45E3C0 before its own vtable. 0x18 bytes (guess for the size: the
   HSI's and the variometer's static objects, which add nothing, are 0x18 bytes long up to the next item, and the first
   own field of every other subclass is at +0x18 or later: Dial.items, Frame.needle, Altimeter's shapes, Adi +0x1C). */
typedef struct Instrument {
  CockpitItem base;          /* +0x00 vtable, x, y, box */
  byte unknown10[8];         /* +0x10 no code found reads or writes it; zero in .data (bss) */
} Instrument;

/* The attitude indicator (vtable 0x45E3B0, over Instrument 0x45E3C0; g_adi 0x4813D0) at (262, 420), box -39, -39 .. 30, 58.
   0x20 bytes: g_lampsReadyStations follows at 0x4813F0. */
typedef struct Adi {
  Instrument base;           /* +0x00 */
  byte unknown18[4];         /* +0x18 */
  void *picture;             /* +0x1C a handle: htan.img, the horizon tape (Adi_load: DataRef_set3; also kept in 0x463804);
                                StaticCtor_g_adi clears it, StaticExit_g_adi frees it (HandleRef_destruct) */
} Adi;

/* An instrument that draws one item at its centre (vtable 0x45E400, Frame_draw 0x454780): one object, the radar
   altimeter (0x481860, at (71, 528), "МЕТРЫ"), with its needle inside (heightAboveGround through the table 0x463110).
   0x35 bytes: g_temp1Needle follows at 0x481898. */
typedef struct Frame {
  Instrument base;           /* +0x00 */
  Needle needle;             /* +0x18 a member (StaticCtor_RadarAltimeter writes its vtable 0x45E3D0 in place); Frame_draw calls its draw */
} Frame;

/* The barometric altimeter (vtable 0x45E410, Altimeter_draw 0x40F430; 0x481528) at (165, 527): two needles on
   smoothedAltitude. 0x2E bytes (the highest field written by StaticCtor_Altimeter is the byte +0x2D; the next item is at
   +0x30). */
typedef struct Altimeter {
  Instrument base;           /* +0x00 */
  NeedleShape metres;        /* +0x18 the long needle (length 0x21, start 5, width 1): a turn per 1000 m */
  NeedleShape kilometres;    /* +0x23 the short one (length 0x12, start 5, width 2): a turn per 30000 m, the inner scale in km */
} Altimeter;

/* The standby compass (vtable 0x45E420 over PanelItem 0x45E4A0; 0x481480) at (575, 68), box -18, -6 .. 18, 6: the picture
   heye.dat (the DataRef at 0x480BB8) moved sideways by the heading. 0x12 bytes (the highest field; the HUD follows at
   +0x18). */
typedef struct Compass {
  CockpitItem base;          /* +0x00 */
  short cardWidth;           /* +0x10 120: the picture moves ((heading & 0x3FFF) + 0x44) * cardWidth / 0x4000 pixels: a full turn */
} Compass;

/* The head-up display (vtable 0x45E450 over PanelItem 0x45E4A0; g_hud 0x481498) at (319, 176), box -127, -127 .. 127, 116.
   0x18 bytes: the α/Ny dial follows at 0x4814B0. */
typedef struct Hud {
  CockpitItem base;          /* +0x00 */
  byte *font;                /* +0x10 g_font8x8 (LoadCockpitFiles): set (driver slot 14) before the heading tape */
  byte *bigFont;             /* +0x14 g_font8x16 (LoadCockpitFiles): the speed and the altitude */
} Hud;

/* One of the five cockpit pictures (vtable 0x45E460, its base 0x45E470 the root; g_cockpitPictures 0x4818D8, 5 of them).
   0x10 bytes: eh_vector_constructor_iterator(&g_cockpitPictures, 0x10, 5, ...). Its +8..+0xE are a place and a size, not
   CockpitItem's x, y and box, so it does not embed CockpitItem. */
typedef struct CockpitPicture {
  struct CockpitItemVtbl *vtable; /* +0x00 */
  void *picture;             /* +0x04 a handle: the next "*0.img" (CockpitPicture_load: DataRef_set2; freed by CockpitPicture_destruct) */
  short left;                /* +0x08 -(the image's short +6): where it starts from the view centre */
  short top;                 /* +0x0A -(the image's short +8) */
  short width;               /* +0x0C the image's short +2 */
  short height;              /* +0x0E the image's short +4 */
} CockpitPicture;

/* The mini-HUD readouts while looking around (vtable 0x45E480, hminihud.dat at the DataRef 0x484D9C; 0x481388): only
   the root's vtable, 4 bytes (g_lampsFlags follows at 0x481390, so typing it CockpitItem would overlap that object). */
typedef struct Readouts {
  struct CockpitItemVtbl *vtable; /* +0x00 */
} Readouts;

/* A filled bar for a value's range (vtable 0x45E490 over PanelItem 0x45E4A0; Bar_construct 0x41D310): the two fuel bars
   (0x481558, 0x481580) and 0x481348 (0x463824: the slats? guess). 0x21 bytes (the highest field; the objects are 0x28 apart). */
typedef struct Bar {
  CockpitItem base;          /* +0x00 x, y; box 0, 0 .. width, height (a negative size goes to box[0]/box[1] and the other is 0) */
  int *value;                /* +0x10 */
  short length;              /* +0x14 the full bar in pixels: height, with flags & 1 width (negative: it grows up or left) */
  short from;                /* +0x16 the value of an empty bar */
  short range;               /* +0x18 to - from */
  byte unknown1A[4];         /* +0x1A */
  byte shift;                /* +0x1E with flags & 2: *value >> shift (else its low short) */
  byte flags;                /* +0x1F 1 horizontal, 2 shift the int */
  byte colour;               /* +0x20 a pair of g_instrumentColours */
} Bar;

/* A rear-view mirror (vtable 0x45E5D0 over PanelItem 0x45E4A0; Mirror_construct 0x42C670; g_mirror1..3 0x481078,
   0x480F10, 0x4811E0), 0x168 bytes: the static objects are 0x168 apart. */
typedef struct Mirror {
  CockpitItem base;          /* +0x00 x, y from the file's first two shorts, box 0, 0 .. its width, height (Mirror_load) */
  Camera camera;             /* +0x10 its own (Camera_construct; Camera_destruct at exit); Mirror_syncCamera copies g_viewCamera's
                                drawFirst, sun, flags, distanceShift into it */
  Pose eye;                  /* +0x115 in the aircraft: the axes turned by the file's pitch (+0x10) and heading (+0x12), the eye
                                offset from the file's +0xA..+0xE; Mirror_draw composes it with the player's drawn pose */
  byte *data;                /* +0x133 the loaded file (LoadDataFile(file)); 0: not loaded, never visible */
  byte *buffer;              /* +0x137 OperatorNew(height * stride): the scene is drawn into it, then copied through the file's spans */
  uint stride;               /* +0x13B the width rounded up to 4 */
  char *file;                /* +0x13F "mirror1.bin".."mirror3.bin" (Mirror_construct) */
  int partsSaved;            /* +0x143 g_mirrorPartsSaved while it draws (0 after loading) */
  short parts[15];           /* +0x147 the player's parts (0x1E bytes) g_mirrorParts points at while it draws */
  byte unknown165[3];        /* +0x165 */
} Mirror;

/* A dial (vtable 0x45E3E0): draws its needles (a 0-ended list) at its centre. */
typedef struct Dial {
  Instrument base;           /* +0x00 vtable 0x45E3E0 */
  CockpitItem **items;       /* +0x18 0-ended: drawn (slot +4) with the view centre moved to the dial's x, y (Dial_draw) */
} Dial;

/* One radar or EOS contact of the player's fire control, 8 bytes. */
typedef struct Contact {
  ObjectRef object;          /* +0x00 */
  short unknown4;            /* +0x04 */
  short unknown6;            /* +0x06 a ratio << 14 (the blip's place? guess) */
} Contact;

/* The player's fire control (g_fireControl, 0x481B80): radar, EOS, the selected weapon and its aiming.
   Its functions are FireControl_*; FireControl_step runs it from PlayerAircraft_update. */
/* joywin.ini (written by the editor's calibration, read by LoadJoywinIni into g_joywin), 86 bytes. */
typedef struct JoyAxis {
  short centre;              /* +0x00 raw */
  short deadZone;            /* +0x02 always 0 */
  short below;               /* +0x04 the lowest raw value in the file; LoadJoywinIni makes it centre - lowest */
  short above;               /* +0x06 the highest raw value; made highest - centre */
} JoyAxis;

typedef struct Joywin {
  byte unknown0;             /* +0x00 */
  byte axes;                 /* +0x01 1 X, 2 Y, 4 rudder, 8 throttle */
  short buttons[16];         /* +0x02 */
  JoyAxis x;                 /* +0x22 */
  JoyAxis y;                 /* +0x2A */
  JoyAxis rudder;            /* +0x32 */
  short unknown3A;           /* +0x3A */
  short throttleCount;       /* +0x3C pairs in throttleTable (TableLookup) */
  short throttleTable[12];   /* +0x3E (raw, throttle) pairs */
} Joywin;

typedef struct FireControl {
  ushort flags;              /* +0x00 4 radar on, 0x10 radar searching (HUD И), 0x20 EOS on, 0x40 EOS searching (HUD Т), 8, 0x80 ripple */
  short contactCount;        /* +0x02 (guess) */
  short currentContact;      /* +0x04 index into contacts */
  Contact contacts[10];      /* +0x06 up to 0x463922 of them */
  ObjectRef target;          /* +0x56 the locked target: PlayerAircraft_radarTarget, the missiles' target */
  ObjectRef groundTarget;    /* +0x5A the aim point's object; bombs and rockets are released at it */
  uint scanClock;            /* +0x5E g_simClock of the next scan */
  byte unknown62[0xC];       /* +0x62 the target's direction and distance while tracking */
  short unknown6E;           /* +0x6E the weapon's u.gun.muzzleSpeed: for a missile its minRange (distance >> 8) */
  short shotKind;            /* +0x70 the weapon's shotKind: for a missile its range (distance >> 8), the launch zone and the HUD's scale */
  short unknown72;           /* +0x72 */
  short unknown74;           /* +0x74 */
  short unknown76;           /* +0x76 */
  short unknown78;           /* +0x78 */
  short unknown7A;           /* +0x7A */
  short unknown7C;           /* +0x7C a scale (MulFrac14) of the HUD's x (Hud_draw) */
  short unknown7E;           /* +0x7E the same for y */
  short unknown80;           /* +0x80 */
  short unknown82;           /* +0x82 */
  short lookAzimuth;         /* +0x84 where the pilot looks in the cockpit (CockpitView_command sets it from the view's pan; 0 ahead):
                                DrawCockpitView reads it; recorded each step into a track (guess: the helmet's sight) */
  short lookElevation;       /* +0x86 */
  byte unknown88[0x8];       /* +0x88 */
  short targetRange;         /* +0x90 1/16 km: the HUD's range readout (guess) */
  short unknown92;           /* +0x92 */
  short canFire;             /* +0x94 set by the aim mode each step: the trigger fires only then */
  uint lastShotClock;        /* +0x96 a shot needs WeaponType.unknown1D steps since it */
  short unknown9A;           /* +0x9A */
  short groundStep;          /* +0x9C the ground radar's step (2 cursor) */
  short unknown9E;           /* +0x9E */
  int pointX;                /* +0xA0 the locked ground point */
  int pointY;                /* +0xA4 */
  int pointZ;                /* +0xA8 */
  short cursorX;             /* +0xAC the radar cursor, moved by the keys (0x462A32 bits 0x1000..0x8000) */
  short cursorY;             /* +0xAE */
  byte unknownB0[0x1E];      /* +0xB0 */
  short rounds;              /* +0xCE how many the selection still fires; at 0 the next weapon is selected */
  ushort readyStations;      /* +0xD0 a bit per station that fires next */
  ushort selectedStations;   /* +0xD2 a bit per station holding the selected weapon */
  byte radarMode;            /* +0xD4 g_radarModes: 0 off, 1 search, 2 close combat, 3 track, 4/5/6 ground (start, cursor, locked) */
  byte aimMode;              /* +0xD5 g_aimModeSteps (FireControl_setAimMode) */
} FireControl;

/* The navigation computer (g_navigation, 0x482090), 0x4C bytes: the steering of the НАВ submodes МАРШ (route),
   ВОЗВ (return) and ПОС (landing) (g_navModeSteps by mode), read by the HUD, the ADI and the HSI. Checked in the
   running game 2026-12-13 (docs cockpit.md). Two angle conventions: legCourse is a compass course (clockwise),
   wantedCourse is in SimObject.heading's (counter-clockwise: compass = 0x4000 - heading). */
typedef struct Navigation {
  ushort legCourse;          /* +0x00 compass course of the leg (previous to current waypoint) or the runway's; HSI bearing pointer */
  short airfield;            /* +0x02 the home airfield, an index into g_airfields (0..5); ВОЗВ steps through them on the key */
  byte *approach;            /* +0x04 that airfield's approach data (Airfield_setupApproach): +0x14 heading, +0x1C the point
                                ВОЗВ flies to, +0x2C the threshold, +0x4E the distance ПОС starts the glide path */
  short *approachSpeeds;     /* +0x08 4 speeds of g_approachSpeeds, chosen by PlayerAircraft +0x32C at the glide path */
  byte landingPhase;         /* +0x0C ПОС: 1 towards the runway, 2 on the glide path (the deviation bars), 3 the flare */
  short directorBank;        /* +0x0D the director's bank (the ADI, the HUD's ring) */
  short directorPitch;       /* +0x0F the director's pitch, smoothed */
  short wantedSpeed;         /* +0x11 0.5 m/s: the waypoint's speed; the HUD prints it * 9 / 5 km/h above the speed */
  short wantedAltitudeM;     /* +0x13 m: printed above the altitude */
  ushort wantedCourse;       /* +0x15 heading convention, towards the point; HSI course arrow */
  int wantedAltitude;        /* +0x17 world units */
  int altitudeError;         /* +0x1B summed altitude error (+-15000), Navigation_holdAltitude */
  int distance;              /* +0x1F world units to the point: the HUD prints / 3200 (km, one decimal), the HSI's KM / 32000 */
  short courseError;         /* +0x23 to the point, relative to the track */
  short unknown25;           /* +0x25 cleared by Navigation_nextMode */
  short localizer;           /* +0x27 ПОС phase 2: the deviation bars (HSI, HUD) */
  short glidePath;           /* +0x29 */
  byte unknown2B[0x18];      /* +0x2B */
  int lateral;               /* +0x43 ПОС: the offset from the runway's line (Navigation_alignRunway) */
  int flareTimer;            /* +0x47 ПОС phase 3: 0xF0 steps */
  byte mode;                 /* +0x4B 0 off, 1 route, 2 return, 3 landing: the index into g_navModeSteps */
} Navigation;

/* A ground or sea unit as the mission file has it (record type 2), 0x15 bytes. */
typedef struct MissionUnitRecord {
  byte flags;                /* +0x00 0x80: kept in a list, not placed; 0x40: by chance (1 in 8 it is missing), skill random */
  byte unknown1;             /* +0x01 */
  byte side;                 /* +0x02 0..4 */
  byte type;                 /* +0x03 an index into g_groundUnitTypes; 0xFF: a plain GroundObject of kind */
  Vec3i pos;                 /* +0x04 world units */
  short heading;             /* +0x10 becomes SimObject.heading */
  byte skill;                /* +0x12 clamped to the mission's limits */
  ushort kind;               /* +0x13 for type 0xFF */
} MissionUnitRecord;

/* A ground unit's radar or other sensor (static tables 0x467E48..0x468188, 14 of them, 0x40 bytes): the search
   sensor of a GroundUnitType (GroundSensor) and the radar of each of its fire channels (FireChannel); the limits
   RadarType_canSee checks. Distances and heights in world units (32 = 1 m), cosines and sines 0x4000 = 1. */
typedef struct RadarType {
  ushort flags;              /* +0x00 & 0xF the emitter's kind for the RWR (1..5); 0x10 a radar (messages 3, 1, 4; its range by
                                the target's size, aspect and ECM); 0x20 not a radar (Igla, Strela-10: range by the target's
                                ecm & 0x3F, 8 km at 0); 0x400 an early warning radar (any side's targets, contacts to
                                g_sideContacts); 0x80, 0x200 not read here */
  int targets;               /* +0x02 the targets a fire channel holds at once (FireChannel.count): 1, 4 (Tor), 6 (S-300, Slava) */
  int searchRange;           /* +0x06 searching (GroundSensor_scan, FireChannel_engage); message 3 within half of it
                                (EWRs 16,000,000 = 500 km, Buk 120 km, Kub 80 km, Shilka 6 km) */
  int searchMin;             /* +0x0A the nearest target searched */
  int maxHeight;             /* +0x0E the target's highest pos.y */
  int minHeight;             /* +0x12 the target's lowest pos.y, less within 0x10000 of the unit */
  int trackRange;            /* +0x16 tracking (FireChannel_track) and a contact's radar range (Kub 60 km, Shilka 4.5 km) */
  int trackMin;              /* +0x1A */
  int maxSpeed;              /* +0x1E the fastest target searched (SimObject.speed, 0.5 m/s) */
  int minSpeed;              /* +0x22 the slowest (10 m/s for some: no ground traffic) */
  int scanPeriod;            /* +0x26 steps between scans (GroundSensor.countdown; the EWRs 160 = 10 s) */
  int memory;                /* +0x2A TargetSlot.seen while seen; a look without seeing takes 0x20 off, at 0 the slot is freed */
  int beamCos;               /* +0x2E a channel's targets must lie within this cosine of its antenna (0x3F07 = 10 degrees) */
  int maxElevation;          /* +0x32 sine of the highest elevation it searches (0x2923 = 40 degrees) */
  int channelRange;          /* +0x36 & ~1, in 32768 units (about 1 km): a CombatUnit gives a contact to a channel this near
                                (or the last free one of the same radar within twice it): Shilka 2, Osa 8, Kub 16, S-300 32 */
  byte unknown3A[6];         /* +0x3A zero */
} RadarType;

/* A ground launcher's or gun's type (static, 0x4681C8..0x468498, 19 of them, 0x28 bytes): MountEntry.type. */
typedef struct MountType {
  int range;                 /* +0x00 & ~1, in 32768 units (about 1 km): the farthest target it is given (Kub 16, S-300 32, guns
                                2..4); bit 0: a gun (WeaponMount_fireGun), else WeaponMount_fireMissile */
  struct WeaponType *weapon; /* +0x04 */
  int rounds;                /* +0x08 WeaponMount.count when loaded (missiles 1..6, guns 3000) */
  int delay;                 /* +0x0C at least this many steps from one launch to the next (guns: between bursts) */
  int maxElevation;          /* +0x10 sine of the highest aim (0x3FC1 = 85 degrees) */
  int minElevation;          /* +0x14 sine of the lowest (0xB1D = 10 degrees for missiles, 0 guns and S-300) */
  int reloadTime;            /* +0x18 steps until an empty mount is loaded again (MountReload; Kub 9600 = 10 min) */
  short muzzle;              /* +0x1C how far along the aim the shot starts */
  short unknown1E;           /* +0x1E 0 */
  short unknown20;           /* +0x20 */
  byte unknown22[6];         /* +0x22 0 */
} MountType;

/* One mount of a GroundUnitType (its mounts array, 0x12 bytes). */
typedef struct MountEntry {
  MountType *type;           /* +0x00 */
  Vec3s offset;              /* +0x04 its place on the unit (the unit's axes: x forward, y up, z to the side) */
  short arcCos;              /* +0x0A 0: any direction; else it aims within the cone of this cosine around the unit's nose
                                (negative: around its tail) (WeaponMount_aimMissile) */
  short side;                /* +0x0C with arcCos 0: -1 or 1 keeps the aim off one side of the unit (ships' port and starboard) */
  RadarType *radar;          /* +0x0E the fire channel's radar that directs it: a slot of that channel takes only these mounts */
} MountEntry;

/* An entry of g_groundUnitTypes (0x468B90, 30 of them, static data), 0x24 bytes. */
typedef struct GroundUnitType {
  short kind;                /* +0x00 becomes SimObject.kind */
  char name[0x10];           /* +0x02 "Kub lnch", "Osa-AK", "Shilka", ... */
  ushort classFlags;         /* +0x12 & 0xF: which class (1..7, see docs mission.md); 0x10: also a SamSite */
  RadarType *sensor;         /* +0x14 the search sensor's radar (GroundSensor), 0 none */
  ushort mountCount;         /* +0x18 */
  MountEntry *mounts;        /* +0x1A mountCount entries (WeaponMount) */
  ushort channelCount;       /* +0x1E */
  RadarType **channels;      /* +0x20 channelCount radars, one per FireChannel; launchers and radars with the same array belong
                                to one system (SamSite_link) */
} GroundUnitType;

/* The head of the mission file, 0x27 bytes (g_missionHeader, read after the version). */
typedef struct MissionHeader {
  byte unknown0[6];          /* +0x00 */
  uint stamp;                /* +0x06 timeGetTime when the mission was made (a seed? guess) */
  byte playerSide;           /* +0x0A */
  byte unknownB;             /* +0x0B */
  byte minSkill;             /* +0x0C the pilots' and units' skills are clamped to these */
  byte maxSkill;             /* +0x0D */
  byte unknownE[0x19];       /* +0x0E */
} MissionHeader;

/* What a weapon does when it goes off (WeaponType.warhead, read by Explode 0x42FA60), 6 bytes. */
typedef struct Warhead {
  short kind;                /* +0 which effects it makes: 1 GSh3/M61 shells, 2 ships' and SAM guns, 3 air-to-air and SAM missiles,
                                5 bombs and air-to-ground missiles, 6 rockets and PB/OFAB/RBK, 7 BetAB/BRAB, 8 ZAB, 9 OAB */
  short damage;              /* +2 taken off SimObject.health of what it hits (Damage), or of every aircraft near */
  short radius;              /* +4 metres: with no direct hit, aircraft within radius + 10 m are damaged (guess for the unit) */
} Warhead;

/* An entry of a missile's motor table (WeaponType.missile.motor), 6 bytes: from this age on the speed
   changes by accel every 1/16 s step. R-27R: +22 from 0, -2 from 64 (4 s), 0 from 764. */
typedef struct MotorStep {
  int fromAge;               /* +0 Missile.age */
  short accel;               /* +4 added to SimObject.speed (0.5 m/s) every step */
} MotorStep;

/* The rest of a gun's or a rocket's WeaponType (categories 1, 3; entries 0x40 and 0x38 bytes). */
typedef struct GunTail {
  short muzzleSpeed;         /* +0x2F 0.5 m/s, added along the shooter's nose (GSh3 1720 = 860 m/s, S-8 1100) */
  byte unknown31[0x11];      /* +0x31 */
} GunTail;

/* The rest of a bomb's WeaponType (category 2, entries 0x40 bytes). */
typedef struct BombTail {
  short unknown2F;           /* +0x2F */
  int burstHeight;           /* +0x31 world units: it goes off at this height (RBK-500, OAB-25 320 = 10 m); BetAB-500 (2080) fires its rocket there (guess) */
  int unknown35;             /* +0x35 -32 for OFAB-250, BetAB-500, BRAB-25 */
  byte unknown39[0x7];       /* +0x39 */
} BombTail;

/* The rest of a missile's WeaponType (category 4, entries 0x48 bytes; also the SAMs 52..60). */
typedef struct MissileTail {
  short minRange;            /* +0x2F distance >> 8 (8 m): R-60 25 = 200 m, R-27R 62, R-33E 125, Kh-29 250, 48N6E 500 = 4 km;
                                the player's launch zone (FireControl.unknown6E) and the ground launchers' */
  short unknown31;           /* +0x31 a cosine: 0x376C (30 degrees) most, R-73 0x2D41 (45): a launch cone? (guess) */
  short seekerCos;           /* +0x33 the cosine of the seeker's half-angle: with the target outside it the guidance is lost
                                (R-27R, R-60 0x3106 = 40 degrees, R-73 0x2000 = 60 degrees) */
  short meanSpeed;           /* +0x35 0.5 m/s (1000 for most, 48N6E 2600): the time of flight = distance / (meanSpeed - closing)
                                (WeaponMount_fireMissile, the player's fire control) */
  short maxSpeed;            /* +0x37 0.5 m/s (2000 = 1000 m/s): above it SimObject.speed falls by 1/16 a step */
  byte guideAfter;           /* +0x39 1/16 s steps after the launch it flies along its velocity before it guides */
  int flightTime;            /* +0x3A 1/16 s steps until it goes off by itself (R-27R 760 = 47.5 s) */
  short turnLimit;           /* +0x3E the most it turns towards the target in a step (guess) */
  MotorStep *motor;          /* +0x40 its motor table (Missile.motor walks it) */
  ushort guidance;           /* +0x44 how it flies (read as a word by Missile_step):
                                1, 2 (low byte, Missile_construct): 2 falls away down at the launch (R-33E, the air-to-ground
                                ones) instead of being pushed ahead; 4 starts straight up (9M330, 48N6E);
                                8 cruise: holds a height (40 m, 7 m within 50 km; Kh-35, Kh-55, Kh-59, Kh-65);
                                0x10 leads the target (air-to-air, SAMs) and goes off when it passes it;
                                0x20, 0x40 climbs above the line to a far target (air-to-ground), 0x200 more;
                                0x80 weaves while far from the target (the infrared ones) and ignores decoys in the lead;
                                0x100 with 8: follows the terrain 100 m above it (Kh-55, Kh-59, Kh-65);
                                0x200 (Kh-15 only): also its speed in a dive depends on the height */
  byte collisionFlags;       /* +0x46 its Collision.flags */
  byte unknown47;            /* +0x47 */
} MissileTail;

/* A weapon type (g_weaponTypes, static data; entries 0x30..0x48 bytes by category: the head, then a tail). */
typedef struct WeaponType {
  byte index;                /* +0x00 its index in g_weaponTypes, written at start by InitWeaponTypes; saved instead of the pointer */
  uint kind;                 /* +0x01 the code reads these 4 bytes as one int: the low byte the guidance, the next the category
                                (kind >> 8: 1 gun, 2 bomb, 3 rocket, 4 missile, 8 fuel tank, 0x10 jammer), the high bytes 0.
                                Guidance: high nibble the family (kind & 0x7F0 compares family and category): 0x10 air-to-air
                                (0x11/0x12 infrared, 0x13 radar, 0x14 active radar), 0x20 air-to-ground (0x20 unguided,
                                0x21 PB-250, 0x22 KAB, 0x23 RBK, 0x24 BetAB, 0x25/0x26 TV/laser? guess, 0x28 SAM by command),
                                0x60 (0x67 active radar: Kh-31A, Kh-35), 0x80 (0x89 anti-radar: Kh-31P, Kh-25P) */
  char label[12];            /* +0x05 the short name in the game's Cyrillic font, for the HUD */
  char name[0xC];            /* +0x11 "R-27R", "FAB-500", ... */
  byte unknown1D;            /* +0x1D 1 guns, 0x20 missiles, 0x30 bombs and tanks, 0x50 heavy missiles */
  int mass;                  /* +0x1E kg (R-60 45, R-27R 253, FAB-250 250): taken off the aircraft when released */
  byte drag;                 /* +0x22 taken off g_flightData.storesDrag when released */
  int pylonKind;             /* +0x23 SimObject.kind of the store on the pylon (a missile flies as this kind; rocket pods: the pod) */
  Warhead warhead;           /* +0x27 */
  short shotKind;            /* +0x2D guns, rockets, bombs: the kind of the object fired (equal to pylonKind: the station empties
                                with the last one); missiles: the range, distance >> 8 (8 m: R-27R 2750 = 22 km, R-33E 50 km,
                                48N6E 85 km; Stations_selectBest takes the largest) */
  union {
    GunTail gun;             /* categories 1, 3 */
    BombTail bomb;           /* category 2 */
    MissileTail missile;     /* category 4 */
  } u;                       /* +0x2F */
} WeaponType;

/* The player's controls after trim and autopilot (g_controls, 0x481B58), 0x24 bytes. Controls_update runs
   the autopilot functions in modes & active, then output = the stick (g_ctlPitch, ...) + trim, clamped. */
typedef struct Controls {
  ushort modes;              /* +0x00 autopilot functions asked for: 1 engage, 2 release, 4 bank, 8 pitch, 0x20 altitude */
  ushort active;             /* +0x02 the ones running */
  short bankGain;            /* +0x04 */
  short pitchGain;           /* +0x06 */
  short targetPitch;         /* +0x08 0x4000 = a full turn */
  short targetBank;          /* +0x0A */
  byte unknownC[0x4];        /* +0x0C */
  short pitchTrim;           /* +0x10 +-0x800 */
  short rollTrim;            /* +0x12 */
  short rudderTrim;          /* +0x14 */
  short throttleTrim;        /* +0x16 */
  short pitch;               /* +0x18 -0x1000..0x800: what the flight model gets */
  short roll;                /* +0x1A +-0x1000 */
  short rudder;              /* +0x1C +-0x11F8 */
  short throttle;            /* +0x1E 0..0x1000 (0xDE8 without afterburner): <0x333 idle, 0xDE8 full military power */
  int targetAltitude;        /* +0x20 pose.pos.y when altitude hold was engaged (at least 0x640) */
} Controls;

/* The air of the mission (g_atmosphere, record 10 of the mission), 0x34 bytes. */
typedef struct Atmosphere {
  short density;             /* +0x00 sea-level density factor, 0x4000 = 1 (guess) */
  short soundSpeed;          /* +0x02 factor of the speed of sound, 0x4000 = 1 (guess) */
  byte unknown4[0x24];       /* +0x04 */
  int unknown28;             /* +0x28 the camera is compared with it + 0x3200 (cloud height? guess) */
  byte unknown2C[0x4];       /* +0x2C */
  short unknown30;           /* +0x30 */
  byte unknown32[0x2];       /* +0x32 */
} Atmosphere;

/* The player's aircraft data (g_flightData, 0x463C50): two engines, then constants of the flight model. */
/* A row of the flight model's table by Mach (FlightData.dragRow), 0x1C bytes: the values at mach and their change
   per 0x1000 of Mach above it. */
typedef struct MachDragRow {
  int mach;                  /* +0x00 */
  int zeroLiftDragB;         /* +0x04 */
  int zeroLiftDragBSlope;    /* +0x08 */
  int liftSlopeBase;         /* +0x0C */
  int liftSlopeBaseSlope;    /* +0x10 */
  int inducedDrag;           /* +0x14 */
  int inducedDragSlope;      /* +0x18 */
} MachDragRow;

/* A row of the second table by Mach (FlightData.limitRow), 0x14 bytes; interpolated with dragRow's mach as the base
   (read: so both tables have the same Mach points, guess). */
typedef struct MachLimitRow {
  int mach;                  /* +0x00 */
  int unknown94;             /* +0x04 FlightData.unknown94 */
  int unknown94Slope;        /* +0x08 */
  int alphaLimit;            /* +0x0C */
  int alphaLimitSlope;       /* +0x10 */
} MachLimitRow;

/* g_flightData.engineStep: Engine_run, Engine_burning or Engine_stopped (__thiscall: ghidra_names.txt sets it, t). */
typedef void EngineStepFn(struct FlightData *this, int engine);

/* ---- The function tables called through an index (docs su27-flanker-c engine.md, fire-control.md, ai.md) ---- */

/* g_fmRegimes (0x462430, 7): PlayerAircraft_fmGround, _fmFlight (x3), _fmDeparture, _fmCobra, _fmDestroyed (read in
   .data); returns 2 when the aircraft hit the ground, else 0 (PlayerAircraft_step ends the flight by it). */
typedef int FmRegimeFn(struct PlayerAircraft *this);

/* g_radarModes (0x462860, 8: FireControl_none, _radarSearch, _radarCloseCombat, _radarTrack, _radarGroundStart,
   _radarGroundCursor, _radarGroundLocked, NULL) and g_aimModeSteps (0x462880, 12: FireControl_none, _aimRadarMissile ..
   _aimNone) (read in .data); FireControl_step calls both. */
typedef void FireControlStepFn(struct FireControl *this);

/* g_navModeSteps (0x462B48, 4): Navigation_off, _route, _return, _landing (read in .data). */
typedef void NavigationStepFn(struct Navigation *this);

/* g_aiModes (0x464790, 13): AiMode_route .. AiMode_missileDefence (read in .data); -1: the waypoint is done. */
typedef int AiModeFn(struct AiAircraft *this);

/* VectorConstruct's element constructor (__thiscall: VectorConstruct calls it with ECX = the element, MOV ECX,ESI;
   CALL EBP at 0x40112B): RadarScreenContact_construct. Returns the element. */
typedef void *ElementConstructFn(void *this);

typedef struct FlightData {
  byte unknown0[0xC];        /* +0x00 */
  int unknownC;              /* +0x0C copied to unknown18[engine] while the engine gives no thrust */
  int maxThrust;             /* +0x10 thrust at full military power (throttle 0xDE8) */
  int afterburnerThrust;     /* +0x14 thrust per 0x1000 of throttle above 0xEA6 */
  int unknown18[2];          /* +0x18 */
  int zeroLiftDragA;         /* +0x20 a part of the drag at zero lift (0 in the clean Su-27) */
  int thrust[2];             /* +0x24 per engine, follows the throttle by 1/16 or 1/32 a step */
  int unknown2C;             /* +0x2C 2972 like the thrust; with a flag 0x40/0x80 of 0x4820E0 it turns the aircraft (one engine? guess) */
  int fuel;                  /* +0x30 kg * 1024 (the fuel gauge shows fuel >> 10, checked in the game); at 0 both engines stop (Engine_stopped) */
  int rpm[2];                /* +0x34 0xA8C idle, 0x1000 full military power, more with afterburner */
  int temperature[2];        /* +0x3C the engine's temperature (deg C? guess): (rpm - 0xA8C) / 4 + 320 while running; Engine_burning
                                raises it by 2 a step, at 900 the engine stops; the cockpit's gauges show it */
  EngineStepFn *engineStep[2]; /* +0x44 Engine_run, or Engine_stopped */
  int unknown4C;             /* +0x4C */
  struct MachDragRow *dragRow; /* +0x50 the row of the Mach table at or below the current Mach (PlayerAircraft_step moves it
                                along and interpolates zeroLiftDragB, liftSlopeBase and inducedDrag from it) */
  struct MachLimitRow *limitRow; /* +0x54 the same for unknown94 and alphaLimit */
  int unknown58;             /* +0x58 accel.z: (x * it >> 12) * qPerMass4 >> 12 (guess: the side force per sideslip) */
  int unknown5C;             /* +0x5C */
  int unknown60;             /* +0x60 921: the yaw from the rudder is multiplied by it */
  int unknown64;             /* +0x64 added to pitchStability (PlayerAircraft_step). int: a byte array, the C took its address (phase 5, 2026-12-14) */
  int pitchDamping;          /* +0x68 -26123: alphaRate is damped by it (guess) */
  byte unknown6C[0x8];       /* +0x6C */
  int zeroLiftDragB;         /* +0x74 73: a part of the drag at zero lift */
  int inducedDrag;           /* +0x78 5072: drag per lift squared */
  int liftSlopeBase;         /* +0x7C 28317, as liftSlope: the pitch control is scaled by it */
  int pitchMoment0;          /* +0x80 0: the trimmed alpha is (pitchMoment0 - 0x481D20) / pitchStability (guess) */
  int liftSlope;             /* +0x84 28317: accel.y = (alpha + zeroLiftAlpha) * liftSlope >> 12 * qPerMass4 >> 12 (checked in the running game) */
  int pitchStability;        /* +0x88 -17840 (guess) */
  int zeroLiftAlpha;         /* +0x8C added to alpha before the lift (guess) */
  int storesDrag;            /* +0x90 part of the drag: every released weapon takes its WeaponType.drag off */
  int unknown94;             /* +0x94 3594 */
  int alphaLimit;            /* +0x98 1297 = 28.5 degrees: the most alphaTarget (the least is -0x38E, -20 degrees) */
} FlightData;

/* ---- Objects of the world: the root class and the aircraft (docs: su27-flanker-c docs/engine.md) ---- */

/* A pose in finer integers, 0x30 bytes (AxesToFine / PosToFine make it from a Pose: everything << 3):
   axes 0x20000 = 1, pos in 1/8 world unit. */
typedef struct PoseFine {
  Vec3i axis[3];
  Vec3i pos;
} PoseFine;

/* The root of the objects in the world (SimObject_construct, vtable 0x45E238), 0xA2 bytes
   (SimObject_new clears what comes after them). A C++ class; the classes below start with these. */
typedef struct SimObject {
  struct SimObjectVtbl *vtable; /* +0x00 slots: see docs engine.md */
  int refCount;              /* +0x04 references (ObjectRef_set); 0 when made by Object_new (it marks +4 with 0x1C42), else 1 so a static
                                object is never deleted; deleted (slot +0x00) when it falls to 0 */
  struct SimObject *next;    /* +0x08 the object list g_objectList */
  struct SimObject *hashNext; /* +0x0C the chain of its bucket in the table of ids (FindObject) */
  short id;                  /* +0x10 given by AddObject */
  byte side;                 /* +0x12 compared with the side of a flight group (guess) */
  Pose pose;                 /* +0x13 where the simulation has it: axes 0x4000 = 1, pos in world units */
  Pose drawn;                /* +0x31 where it is drawn: pose moved ahead by predictDrawn (slot +0x2C) */
  PoseFine poseFine;         /* +0x4F pose in finer units (slot +0x4C returns it) */
  uint kind;                 /* +0x7F (kind & 0x1FF) indexes the table of 0x12-byte entries at 0x47E9B0 */
  int health;                /* +0x83 from the kind table (+4); Damage takes a warhead's damage off, at 0 or less it is destroyed */
  uint flags;                /* +0x87 0x2000 step, 0x4000 flight model and predictDrawn, 0x8000 alive, 0x10000 aircraft */
  byte unknown8B;            /* +0x8B a bit per side (1 << side) (guess); saved with changed bit 2 after +0x8C */
  byte ecm;                  /* +0x8C & 0x3F the jamming level: the ECM key (command 0x12) toggles 0x81, a Sorb pod starts at 0x42,
                                0x40/0x80 mark a change (writeState), the ECM failure leaves 0xC0; radars see 2/45 of their
                                range less a level (RadarRange), radar missiles lead less */
  int heading;               /* +0x8D 14 bits, 0x4000 = a full turn (from the mission record; the player's: atan of axis[0]) */
  int speed;                 /* +0x91 set from the route's waypoint (+0xC) by Aircraft_init (guess: the speed) */
  Vec3s velocity;            /* +0x95 1/8 world unit per flight-model step: MovingObject_flightModelStep adds it to poseFine.pos */
  Vec3s fmVelocity;          /* +0x9B an aircraft's velocity, world units per 1/16 s (its slot +0x44 returns it) */
  byte changed;              /* +0xA1 what slot +0x18 (writeState) saves: 1 identity (kind, side, health, flags; class data),
                                4 position, velocity and angles, 2 +0x8B; 0x10 the missile's target. 0xFF when made */
} SimObject;

/* A walk over g_objectList (ObjectIter_next): the objects that have all of flags. */
typedef struct ObjectIter {
  uint flags;                /* +0x00 SimObject.flags all of which an object must have */
  SimObject *next;           /* +0x04 the next to look at (from g_objectList); ObjectIter_next returns the first with the flags and moves past it */
} ObjectIter;

/* A counted reference to an object (ObjectRef_set 0x419E50: counts the new one's refCount up, the old one's
   down and deletes it at 0), 4 bytes. */
typedef struct ObjectRef {
  SimObject *object;
} ObjectRef;

/* One emitter the RWR (СПО) knows (g_rwrContacts, 0x481C70): kept 6 s after its last message 1, 3 or 4. */
typedef struct RwrContact {
  ObjectRef object;          /* +0x00 */
  int until;                 /* +0x04 g_simClock + 0x60 */
} RwrContact;

/* The buffer an object's state is written into and read from (slots +0x18 / +0x1C: recordings and the
   network game? guess), 12 bytes. */
typedef struct StateBuffer {
  byte *start;               /* +0 */
  byte *cursor;              /* +4 the next byte */
  int size;                  /* +8 */
} StateBuffer;

/* A moving object's check for hits (Collision_init 0x411930, Collision_check 0x411A90), 6 bytes. Each
   part is checked again only after a number of steps it works out from the distance and the speed. */
typedef struct Collision {
  short countdown;           /* +0 1/16 s steps until the next check (the least of the parts below) */
  byte flags;                /* +2 parts: 1 the ground by the terrain (else by pos.y alone), 2 the objects on the terrain tiles
                                (below 200 m), 4 the moving objects with flag 8, 8 passed to the tile check */
  byte groundIn;             /* +3 steps until the ground is checked */
  byte tileObjectsIn;        /* +4 steps until the tiles' objects are checked */
  byte objectsIn;            /* +5 steps until the moving objects are checked */
} Collision;


/* An object placed from a MissionUnitRecord (GroundObject_construct 0x403570, vtable 0x45E068), 0xBF bytes. */
typedef struct GroundObject {
  SimObject base;            /* +0x00 */
  short unknownA2;           /* +0xA2 0 when made; FindNearestGroundObject with flag 0x800 skips objects where it is not 0 */
  ushort cellZ;              /* +0xA4 the 4 km cell (z >> 17) whose CellObjects has its entry */
  ushort cellX;              /* +0xA6 (x >> 17) */
  short cellIndex;           /* +0xA8 its entry there; -1 none */
  MissionUnitRecord record;  /* +0xAA its record, written back by GroundObject_writeRecord */
} GroundObject;

/* ---- The objects on the ground: kinds and the 4 km cells of the map (docs: su27-flanker-c docs/scene-3d.md) ---- */

/* An object kind (SimObject.kind & 0x1FF): g_objectKinds, 0x16B entries (0 empty) read from shplib.bin in SHPLIB.LBB
   by ObjectKinds_load; the box of each kind is in g_kindHalfLength, g_kindHalfHeight, g_kindHalfWidth. */
typedef struct ObjectKind {
  void *shape;               /* +0x00 the model, name.ssh of SHPLIB.LBB; 0 none: not drawn, not put into a cell */
  short radius;              /* +0x04 metres (x 32 world units): DamageArea, Collision_check; Su-27 50, T-72 17 */
  short height;              /* +0x06 the centre above the ground, 1/4 m (x 8 world units): Su-27 20, T-72 5 */
  short drawDistance;        /* +0x08 farther, CellObjects_draw and SimObject_draw make a dot (guess for the unit) */
  ushort flags;              /* +0x0A into SimObject.flags (not 0x7000); 0x3000 the detail level of a cell's object
                                (shown when <= g_objectDetail), 0x800 on the ground, 0x200 a ship, 0x400 and 8 in DamageArea */
  short health;              /* +0x0C SimObject.health at the start */
  byte unknownE;             /* +0x0E 0 in every record */
  byte shapeFlags;           /* +0x0F byte 7 of the model's file */
  short wreck;               /* +0x10 the kind it becomes when destroyed (DestructionEvent_run); 0 it goes */
} ObjectKind;

/* An object of a 4 km cell, 0x10 bytes: the buildings, trees, bridges of the map (CellObjects_read) and the ground
   objects of the mission (GroundObject_updateCell); positions from the cell's corner (MapBlock_origin level 4), >> 3. */
typedef struct CellObject {
  short z;                   /* +0x00 */
  short x;                   /* +0x02 */
  short y;                   /* +0x04 */
  ushort kind;               /* +0x06 0: a free entry */
  short heading;             /* +0x08 */
  short health;              /* +0x0A kept here while no object stands for it */
  GroundObject *object;      /* +0x0C the object made for it (GroundQuery_next) or placed there; NULL none */
} CellObject;

/* The list of a 4 km cell's objects (class 0x2004, vtable 0x45E0D0, g_vtCellObjects): an item of a level-2 map
   block, in its cell's slot (MapBlock_cellObjects); drawn as a part of the terrain (CellObjects_draw). */
typedef struct CellObjects {
  Persistent base;           /* +0x00 vtable g_vtCellObjects */
  short count;               /* +0x04 entries in use */
  short capacity;            /* +0x06 entries; CellObjects_add grows it by 8 (realloc) */
  short next;                /* +0x08 where CellObjects_add looks for a free entry first */
  CellObject entries[1];     /* +0x0A capacity of them */
} CellObjects;

/* (entry, its world position): 0 leaves the entry out of a GroundQuery. */
typedef int GroundQueryFilter(CellObject *entry, Vec3i *pos);

/* A walk over the cells' objects in a square around a point, 0x28 bytes (GroundQuery_init, GroundQuery_next). */
typedef struct GroundQuery {
  ushort flags;              /* +0x00 only kinds with all of these ObjectKind.flags; 0 every kind */
  short bzMin;               /* +0x02 the cells: (z - radius) >> 17 */
  short bzMax;               /* +0x04 */
  short bxMin;               /* +0x06 */
  short bxMax;               /* +0x08 */
  int z;                     /* +0x0A the centre */
  int x;                     /* +0x0E */
  int y8;                    /* +0x12 its y >> 3: the objects count as at height 0 */
  int radius8;               /* +0x16 radius >> 3 */
  GroundQueryFilter *filter; /* +0x1A NULL: none */
  short bz;                  /* +0x1E the cell the walk is in */
  short bx;                  /* +0x20 */
  short index;               /* +0x22 the entry it is at */
  int distance;              /* +0x24 of the object returned last, world units */
} GroundQuery;

/* ---- The map items and the map blocks (docs: su27-flanker-c objects.md "The map's classes", scene-3d.md "Terrain") ---- */

/* A 2D point of a terrain polygon or point list, 4 bytes, in block units (world >> 5); (z, x) as the terrain
   transform's first two axes (DrawTerrain: axis 0 = the camera's z, axis 1 its x; guess for the order from that and
   from the map's z-before-x convention). Built by the no-op constructor NoOp_construct2 0x4138F0 (a C++ element class). */
typedef struct PointZX {
  short z;                   /* +0x00 */
  short x;                   /* +0x02 */
} PointZX;

/* A terrain polygon (class 0x2005, vtable 0x45E1B8, g_vtTerrainPolygon), an item of a TerrainTile; 0x100C bytes as
   Persistent_create and TerrainItems_initVtables make it (room for 1024 points); its size slot: count * 4 + 0xC.
   TerrainTile_read cuts it into convex pieces with the same header (unless in software mode). */
typedef struct TerrainPolygon {
  Persistent base;           /* +0x00 */
  short style;               /* +0x04 the terrain type: entry style * 7 of the camera's style table (Camera +0xDD, +4: fill,
                                colour, colour2, outline, pattern, depth); 5 never drawn, 1 also a PointsItem (camera flag
                                0x10), with camera flag 4 only 8 is drawn */
  short unknown6;            /* +0x06 only copied (into the convex pieces) */
  short detailSize;          /* +0x08 against the short 0x465738: below it skipped, up to twice it only an outline of half
                                the points (guess: the polygon's extent) */
  short count;               /* +0x0A points */
  PointZX points[1024];      /* +0x0C count of them (DrawTerrainPolygon, 2 coordinates per vertex) */
} TerrainPolygon;

/* A list of terrain points (class 0x200E, vtable 0x45E1D0, g_vtTerrainPoints), an item of a TerrainTile; 0x1007 bytes
   as made (1024 points); its size slot: count * 4 + 7. Drawn with camera flag 8 as a PointsItem (lights or dots: guess). */
typedef struct TerrainPoints {
  Persistent base;           /* +0x00 */
  byte colour;               /* +0x04 & 0x1F: an index into g_colourRamps */
  short count;               /* +0x05 */
  PointZX points[1024];      /* +0x07 count of them */
} TerrainPoints;

/* A terrain mesh (class 0x2006, vtable 0x45E188, g_vtTerrainMesh), an item of a TerrainTile: 3D faces over shared
   vertices, the ground the simulation stands on (TerrainHeight, TerrainLineOfSight). Variable length: this header is
   what Persistent_create allocates (0x2C); the whole item is size + 4 bytes (its size slot). Coordinates are in block
   units (world >> 5) as (z, x, y), the terrain transform's axes. Offsets at +0x28/+0x2A count from +2 (the record's
   start in a TerrainTile, guess). Names of +0x1C..+0x26 by their use in TerrainMesh_draw (guess). */
typedef struct TerrainMesh {
  Persistent base;           /* +0x00 */
  ushort size;               /* +0x04 bytes from +4 on (TerrainMesh_size returns it + 4) */
  short radius;              /* +0x06 of the bounding sphere around centre (Camera_sphereInView) */
  short boxMin[3];           /* +0x08 (z, x, y): TerrainMesh_heightAt and SegmentHitsBox test it first */
  short boxMax[3];           /* +0x0E */
  Vec3s centre;              /* +0x14 (z, x, y) in the Vec3s' x, y, z: Transform_distanceTo, Camera_sphereInView */
  short faceRadius;          /* +0x1A a face is skipped when the point is farther than this from its first vertex
                                (ApproxLength2 in TerrainMesh_heightAt, TerrainMesh_hitSegment) */
  short vertexCountLow;      /* +0x1C the vertices transformed when far and without camera flag 0x2000 */
  short vertexCountFar;      /* +0x1E far, with camera flag 0x2000 (colours by distance) */
  short vertexCount;         /* +0x20 near (distance - radius < 4000 and distance < 5001) */
  short faceEndLow;          /* +0x22 far without 0x2000: faces 0 .. this */
  short faceEndFar;          /* +0x24 far with 0x2000: faces 0 .. this; also the first near face (drawn one by one with their
                                own depth, only when facing the camera) and where heightAt and hitSegment start */
  short faceEnd;             /* +0x26 near: faces faceEndFar .. this; the end for heightAt and hitSegment */
  ushort verticesOffset;     /* +0x28 the vertices (Vec3s each, (z, x, y)) at this + 2 + it */
  ushort faceOffsets[1];     /* +0x2A each face at this + 2 + it: {short normal[3]; short count; ushort indices[count]},
                                the first index is the vertex faceRadius counts from */
} TerrainMesh;

/* A record of a TerrainTile: the length, then the item itself with its vtable (the file has a class number there,
   TerrainTile_read puts g_terrainPolygonVtable, g_terrainMeshVtable or g_terrainPointsVtable instead). */
typedef struct TerrainTileRecord {
  ushort length;             /* +0x00 bytes of the item (its vtable included); the next record follows the item */
  Persistent item;           /* +0x02 a TerrainPolygon, TerrainMesh or TerrainPoints, length bytes */
} TerrainTileRecord;

/* A packed list of terrain items (class 0x2003, vtable 0x45E1A0, g_vtTerrainTile): what a tile of the terrain draws
   (TerrainTile_drawItems calls each item's draw) and where the simulation finds the ground (MapBlock_forEachItem).
   8 bytes as Persistent_create makes it (count 0, size 8); TerrainTile_read grows it (MemRealloc) to size. */
typedef struct TerrainTile {
  Persistent base;           /* +0x00 */
  short count;               /* +0x04 records */
  ushort size;               /* +0x06 bytes of the whole object, 8 + the records (TerrainTile_size) */
  TerrainTileRecord records[1]; /* +0x08 count of them; not an array: each is 2 + length bytes */
} TerrainTile;

/* (item, arg): MapBlock_forEachItem's callback for each item of a TerrainTile; nonzero in the low 16 bits stops the
   walk (TerrainItem_hitSegment, TerrainItem_height). */
typedef uint TerrainItemFn(struct Persistent *item, void *arg);

/* The coarse heights of a level-0 block (MapRegion.heights, OperatorNew(0x222) in MapRegion_read), metres
   (TerrainRegionHeight: clamped to 0..2000, << 5). */
typedef struct RegionHeights {
  short unknown0;            /* +0x000 read and written with the rest, never used (guess: the block's highest) */
  short coarse[4][4];        /* +0x002 [bx >> 2 & 3][bz >> 2 & 3]: per 16 km sub-block (TerrainRegionHeight with detail
                                not 4, TerrainLineOfSight_block) */
  short cells[16][16];       /* +0x022 [bx & 15][bz & 15]: per 4 km cell (detail 4, TerrainMaxHeightAlong); 0 the sea
                                (TerrainHeight answers 0 there) */
} RegionHeights;

/* A level-0 map block, 16 x 16 cells (65.5 km) (class 0x2007, vtable 0x45ECB0, g_vtMapRegion; MapRegion_construct
   0x456D00), 0xE bytes: MemAlloc(0xE) in MapBlock_get and MapBlock_load; the file "%3.3x%3.3x.map". */
typedef struct MapRegion {
  Persistent base;           /* +0x00 */
  ushort flags;              /* +0x04 & 1: heights follow in the file */
  RegionHeights *heights;    /* +0x06 NULL without them; freed by MapRegion_destruct */
  struct TerrainTile *tile;  /* +0x0A its items, drawn at TerrainTileTree's level 0 (shift 7) */
} MapRegion;

/* A 4 km cell of a level-2 map block, 8 bytes. */
typedef struct MapCell {
  struct TerrainTile *tile;  /* +0x00 drawn at TerrainTileTree's level 4 (shift 3); MapBlock_forEachItem's list of a cell */
  struct CellObjects *objects; /* +0x04 its buildings, trees and ground units (MapBlock_cellObjects returns &objects) */
} MapCell;

/* A level-2 map block, 4 x 4 cells (16 km) (class 0x2008, vtable 0x45E140, g_vtMapSubBlock; MapSubBlock_construct
   0x40B270), 0x8A bytes: MemAlloc(0x8A) in MapBlock_get and MapBlock_load, the constructor clears +6 and 0x80 bytes
   from +0xA; the file "%3.3x%3.3x%1x.map". */
typedef struct MapSubBlock {
  Persistent base;           /* +0x00 */
  short unknown4;            /* +0x04 read and written (2 bytes), never used (guess: flags as MapRegion's) */
  struct TerrainTile *tile;  /* +0x06 the block's own items, drawn at TerrainTileTree's level 2 (shift 5);
                                MapBlock_forEachItem with level 2 */
  MapCell cells[16];         /* +0x0A [(bx & 3) << 2 | (bz & 3)] */
} MapSubBlock;

/* A map block in the cache (MapBlock_get), 0x12 bytes. */
typedef struct MapBlockSlot {
  struct MapBlockSlot *next; /* +0x00 in its chain of g_mapBlockHash ((bx * 0x20 + level + bz) & 0xFF) */
  byte held;                 /* +0x04 the load argument of a MapBlock_get that loaded it; not evicted while set */
  byte level;                /* +0x05 0, 2, 4 */
  ushort bz;                 /* +0x06 */
  ushort bx;                 /* +0x08 */
  short objects;             /* +0x0A GroundObjects with an entry in its cells: not evicted while above 0 */
  short lastUse;             /* +0x0C g_mapBlockClock when last asked for: the oldest is evicted first */
  struct Persistent *data;   /* +0x0E the block object: a MapRegion (level 0, 0xE bytes) or a MapSubBlock (0x8A bytes),
                                through Handle_make / MapBlock_data (identities); NULL when the file was not there */
} MapBlockSlot;

/* An event that destroys an object in steps (vtable 0x45E610, 0x11 bytes; DamageArea): Event, then these. */
typedef struct DestructionEvent {
  Event base;                /* +0x00 */
  ObjectRef object;          /* +0x0C */
  byte stage;                /* +0x10 DestructionEvent_run: 0 wait, 1 fire, 2 debris, 3 explosion, 4 the wreck */
} DestructionEvent;

/* A ground or sea unit of a type (GroundUnit_construct 0x4183E0, vtable 0x45E2A8), at least 0xCB bytes;
   seven classes below it, by GroundUnitType.classFlags. */
typedef struct GroundUnit {
  GroundObject base;         /* +0x00 */
  GroundUnitType *type;      /* +0xBF */
  int skill;                 /* +0xC3 the record's skill (SamSite) or 0: a contact is taken with a chance 1 / (skill + 1) a scan */
  int unknownC7;             /* +0xC7 skill << 5 */
} GroundUnit;

/* A turning part of a ground unit (an antenna, a turret, a launcher), 8 bytes; its three words go
   into the model item (Antenna_turn). */
typedef struct Antenna {
  ushort bits;               /* +0 0x1FE at first; bit 0 while it works; a launcher's missiles in the others */
  short heading;             /* +2 */
  short pitch;               /* +4 */
  short clock;               /* +6 g_simClock of the last turn: at most 0x100 a step */
} Antenna;

/* A ground unit's search sensor, 0x14 bytes (GroundSensor_scan). */
typedef struct GroundSensor {
  GroundUnit *owner;         /* +0x00 */
  Antenna antenna;           /* +0x04 */
  int countdown;             /* +0x0C steps to the next scan */
  RadarType *type;           /* +0x10 GroundUnitType.sensor */
} GroundSensor;

/* One target of a FireChannel, 0x1E bytes (TargetSlot_set). */
typedef struct TargetSlot {
  int seen;                  /* +0x00 the type's +0x2A while seen, less 0x20 a look while not */
  int active;                /* +0x04 */
  ObjectRef target;          /* +0x08 */
  ObjectRef missile;         /* +0x0C the missile fired at it (told 2 when the slot is cleared) */
  int mount;                 /* +0x10 the WeaponMount (or the SamSite's launcher) chosen, -1 none */
  short mountOwner;          /* +0x14 the id of the unit that chose it */
  int phase;                 /* +0x16 0 choose a mount, 1 fire, 2 the launcher reloads, 3 wait */
  int timer;                 /* +0x1A */
} TargetSlot;

/* A ground unit's fire-control radar, 0xCC bytes (FireChannel_track): up to six targets. */
typedef struct FireChannel {
  GroundUnit *owner;         /* +0x00 */
  int countdown;             /* +0x04 0x20 steps between looks */
  Antenna antenna;           /* +0x08 */
  int count;                 /* +0x10 the type's +2 */
  TargetSlot slots[6];       /* +0x14 */
  RadarType *type;           /* +0xC8 one of GroundUnitType.channels */
} FireChannel;

/* A ground unit's launcher or gun, 0x38 bytes (WeaponMount_fire). */
/* WeaponMount.fire: WeaponMount_fireMissile or WeaponMount_fireGun (__thiscall: set by a t line). */
typedef int FireFn(struct WeaponMount *this, SimObject **shot, int *launchDelay, SimObject *guide);

typedef struct WeaponMount {
  GroundUnit *owner;         /* +0x00 */
  ObjectRef target;          /* +0x04 */
  Antenna antenna;           /* +0x08 */
  int count;                 /* +0x10 rounds left (MountType.rounds when loaded) */
  int burst;                 /* +0x14 a gun's shots in this burst: after 16 it pauses MountType.delay + the unit's skill << 5 */
  int countdown;             /* +0x18 steps until it may fire; 0x18 when a target is set, the time of flight after a launch */
  int unknown1C;             /* +0x1C */
  int distance;              /* +0x20 to the target, at the last fire */
  int closing;               /* +0x24 the target's velocity along the line (world units a step; negative: coming closer) */
  int aspect;                /* +0x28 the line . the target's nose: 0x4000 flying away, -0x4000 head-on */
  MountEntry *entry;         /* +0x2C its entry in GroundUnitType.mounts */
  int wait;                  /* +0x30 a SamSite's launcher: steps since the launch (phase 2 frees it after 0x30) */
  FireFn *fire;              /* +0x34 WeaponMount_fireMissile, or WeaponMount_fireGun with MountType.range bit 0 */
} WeaponMount;

/* The event that loads an empty ground mount again (vtable 0x45ECC8, 0x12 bytes), scheduled by WeaponMount_fireMissile
   and WeaponMount_fireGun MountType.reloadTime steps after the last round. */
typedef struct MountReload {
  Event base;                /* +0x00 */
  short unitId;              /* +0x0C the mount's unit: nothing happens when it is gone */
  WeaponMount *mount;        /* +0x0E */
} MountReload;

/* Class 1 (0x300A): air defence vehicles and ships, 0xFB bytes; sensor, mounts and channels from its type. */
typedef struct CombatUnit {
  GroundUnit base;           /* +0x00 */
  GroundSensor sensor;       /* +0xCB */
  int mountCount;            /* +0xDF */
  WeaponMount *mounts;       /* +0xE3 */
  int launchDelay;           /* +0xE7 steps until the next launch, shared by the mounts */
  int channelCount;          /* +0xEB */
  FireChannel *channels;     /* +0xEF */
  int iterChannel;           /* +0xF3 CombatUnit_nextSlot */
  int iterSlot;              /* +0xF7 */
} CombatUnit;

/* Class 2 (0x3009), 0x103 bytes. */
typedef struct Launcher {
  GroundUnit base;           /* +0x00 */
  WeaponMount mount;         /* +0xCB */
} Launcher;

/* Class 5 (0x3011), 0x197 bytes. */
typedef struct TrackRadar {
  GroundUnit base;           /* +0x00 */
  FireChannel channel;       /* +0xCB */
} TrackRadar;

/* Class 3 (0x3012), 0x1CF bytes: a track radar with a launcher. */
typedef struct LauncherRadar {
  TrackRadar base;           /* +0x000 */
  WeaponMount mount;         /* +0x197 */
} LauncherRadar;

/* Class 6 (0x3014), 0x1AB bytes: a track radar with a search sensor. */
typedef struct SearchTrackRadar {
  TrackRadar base;           /* +0x000 */
  GroundSensor sensor;       /* +0x197 */
} SearchTrackRadar;

/* Classes 4 (0x3013) and 7 (0x3015, the early warning radar), 0xDF bytes. */
typedef struct SearchRadar {
  GroundUnit base;           /* +0x00 */
  GroundSensor sensor;       /* +0xCB */
} SearchRadar;

/* The SAM battery (0x300B), 0x12F bytes: made before a search radar (type flag 0x10); it finds its
   radars and launchers at its first step (SamSite_link) and fires their missiles. */
typedef struct SamSite {
  GroundUnit base;           /* +0x00 */
  int linked;                /* +0xCB */
  int launcherCount;         /* +0xCF */
  int radarCount;            /* +0xD3 */
  int launchDelay;           /* +0xD7 */
  GroundUnit *searchRadar;   /* +0xDB ObjectRefs, as plain pointers to show their fields */
  TrackRadar *radars[6];     /* +0xDF TrackRadar, LauncherRadar or SearchTrackRadar */
  GroundUnit *launchers[12]; /* +0xF7 Launcher or LauncherRadar */
  int iterRadar;             /* +0x127 SamSite_nextSlot */
  int iterSlot;              /* +0x12B */
} SamSite;

/* One weapon station of an aircraft, 6 bytes. */
typedef struct Station {
  short count;               /* +0 rounds, rockets or stores left */
  WeaponType *weapon;        /* +2 0 when empty (or kept while the pylon's store stays, e.g. a rocket pod) */
} Station;

/* Where an aircraft type has its stations: a count, then a Vec3s per station (offset from the aircraft). */
typedef struct StationLayout {
  short count;               /* +0 */
  Vec3s pos[12];             /* +2 */
} StationLayout;

/* An aircraft's weapons (Aircraft.stations, +0x11D), 0x54 bytes: station 0 is the gun. */
typedef struct Stations {
  ushort emptied;            /* +0x00 a bit per station that became empty (bit 0 also when the gun fired) */
  WeaponType *selected;      /* +0x02 the weapon chosen (Stations_select, Stations_selectBest) */
  short selectedStation;     /* +0x06 */
  StationLayout *layout;     /* +0x08 */
  Station station[12];       /* +0x0C */
} Stations;

/* The moving parts of an aircraft (Aircraft +0x107), 0x16 bytes. Bits of on and moving: 1 the gear, 2 the flaps, 4 the
   airbrake, 8 the drag chute, 0x10 (the AI's flaps 0x12: leading edge? guess), 0x20 the afterburner, 0x40; 0x100 the
   wheel brakes (key W held), 0x200 refuel or dump fuel (key L held). The first seven move: position goes 0..the time in
   g_switchTimes (0x465948, steps of 1/16 s: gear 0x40, flaps 0x20, airbrake 0x30, chute 1, 0x10, 0x28, 0x50). */
typedef struct Switches {
  ushort on;                 /* +0x00 what is wanted: Switches_set, _clear, _toggle */
  ushort moving;             /* +0x02 the bits still moving; 0x8000 changed */
  int clock;                 /* +0x04 g_simClock of the last Switches_advance */
  short position[7];         /* +0x08 0 in .. g_switchTimes[n] out */
} Switches;

/* Every aircraft (Aircraft_construct 0x459070, vtable 0x45ECD8, flag 0x10000), 0x182 bytes. */
typedef struct Aircraft {
  SimObject base;            /* +0x00 */
  int createdClock;          /* +0xA2 g_simClock when made (MovingObject_construct, vtable 0x45E760) */
  FlightGroupRecord group;   /* +0xA6 a copy of its flight group's record from the mission (Aircraft_init) */
  byte unknownEA[0x1];       /* +0xEA */
  short alpha;               /* +0xEB the model is turned from fmPose by alpha and beta (PlayerAircraft_updatePose): angle of attack? (guess) */
  short beta;                /* +0xED sideslip? (guess) */
  short indicatedSpeed;      /* +0xEF 0.5 m/s, from the dynamic pressure (0x4080DF); the pitot failure takes 1/4 off; the airspeed needle shows it */
  short mach;                /* +0xF1 from Atmosphere_at, 0x1000 = Mach 1 (checked on the airspeed dial's window) */
  Vec3s rates;               /* +0xF3 turn per flight-model step around the three axes (the player's; split into steps of 0x200) */
  byte unknownF9[0x2];       /* +0xF9 bit 0x20: the gun fired (Stations_release) */
  AircraftType *type;        /* +0xFB its entry in g_aircraftTypes */
  short waypoint;            /* +0xFF the route's waypoint it flies to (index into route) */
  short waypointCount;       /* +0x101 */
  Waypoint *route;           /* +0x103 the flight group's waypoints, 0x12 bytes each */
  Switches switches;         /* +0x107 gear, flaps, airbrake, chute, afterburner (the player's keys G, F, B, P; the AI's modes) */
  Stations stations;         /* +0x11D its weapons (Stations_load from the type's loadout) */
  struct Aircraft *leader;   /* +0x171 the aircraft it follows in its group (Aircraft_topLeader walks up) */
  short joinId;              /* +0x175 the aircraft to join after the take-off */
  short tailId;              /* +0x177 the top leader's: the last aircraft of its flight (Aircraft_flightTail); the flight is
                                that one and its leaders up to the top */
  short targetId;            /* +0x179 the target it fights */
  ushort flightFlags;        /* +0x17B 2 takes orders (Aircraft_tellFlight), 1, 4, 8, 0x10 (has an order), 0x20, 0x8000 */
  char *name;                /* +0x17D its own name (slot +0x34 returns it, or type->name); deleted by the destructor */
  byte unknown181[0x1];      /* +0x181 */
} Aircraft;

/* A radar mode of the AI (g_aiRadarModes 0x47BB00, 6 entries; docs ai.md "Targets, radar and missiles"), 0x10 bytes. */
typedef struct AiRadarMode {
  int checkInterval;         /* +0x00 steps between the checks */
  short searchCos;           /* +0x04 the search cone (cos, 0x4000 = 1) */
  short trackCos;            /* +0x06 the track cone */
  short searchRange;         /* +0x08 */
  short trackRange;          /* +0x0A */
  int pad;                   /* +0x0C */
} AiRadarMode;

/* The other aircraft (AiAircraft_construct 0x4332F0, vtable 0x45E710), 0x256 bytes, made by
   FlightGroup_spawn (0x429A70) for every aircraft of a flight group but the player's. */
typedef struct AiAircraft {
  Aircraft base;             /* +0x00 vtable 0x45E710 */
  Collision collision;       /* +0x182 */
  int skillShift;            /* +0x188 3 - (the pilot's skill & 3): 0 the best; reaction times are 0x10 << it */
  int reactionTime;          /* +0x18C 0x10 << skillShift */
  int pitchLimitBase;        /* +0x190 type +0x47 times the air's factor (guess) */
  int reaimIn;               /* +0x194 down by 1 a step: AiAircraft_flyManoeuvre aims again at 0 (then 16, 80 below manoeuvre 4) */
  int manoeuvreTime;         /* +0x198 down by 1 a step: AiAircraft_engage chooses again at 0; AiAircraft_pursue returns 1 at 0 */
  int fuel;                  /* +0x19C seconds (AircraftType +0x53): -1 a second, 4 more with afterburner; below 10 it goes home */
  int terrainIn;             /* +0x1A0 steps until it looks at the terrain ahead again (aiFlags 0x40) */
  int wantedHeight;          /* +0x1A4 the waypoint's y, or the terrain ahead */
  byte *approach;            /* +0x1A8 the NearestApproach data it lands on (+0x1C, +0x2C the points, +0x56 the touchdown, +0x68 the
                                runway's axis); Approach_release in the destructor */
  int targetRange;           /* +0x1AC the distance to the target >> 8 (8 m) (AiAircraft_measure) */
  int rangeRate;             /* +0x1B0 (the target's velocity - its own) . the line of sight; > 0 opening */
  int targetCos;             /* +0x1B4 the line of sight . its own nose (0x4000 = 1) */
  int aspectCos;             /* +0x1B8 the line of sight . the target's nose (> 0: behind it) */
  Vec3s toPoint;             /* +0x1BC the horizontal direction to the point it flies to */
  Vec3s wantedUp;            /* +0x1C2 the up axis it banks to while it turns */
  int wantedSpeed;           /* +0x1C8 the waypoint's speed */
  int pitchLimit;            /* +0x1CC wantedRates.z at most this (at least 0x47) */
  int minSpeed;              /* +0x1D0 by the height (a stall speed? guess) */
  int maxSpeed;              /* +0x1D4 from a table of its type by bands of 2 km of height */
  int modeStep;              /* +0x1D8 the step of route, take-off, landing, mode 10 */
  int nearPoint;             /* +0x1DC 2: the point is closer than the turn needs */
  int manoeuvre;             /* +0x1E0 the step of AiAircraft_flyTo (0..3), 0xD rejoin */
  int phase;                 /* +0x1E4 the step of the mode */
  int turnStep;              /* +0x1E8 the step of AiAircraft_turnTo (1..4) */
  int slowIn;                /* +0x1EC every 16 steps (when it reaches 0) the slow part: speed, fuel, the air */
  int accel;                 /* +0x1F0 the speed term: the type's climb boost, after the touchdown the type's +0x2F (brakes) */
  int trimAlpha;             /* +0x1F4 alpha goes to 2 * rates.z + this; turns set (800 - mach) / 4 */
  Vec3s wantedRates;         /* +0x1F8 what the mode asks for: rates.x takes x, rates.y and .z move half way every step */
  int targetDistance;        /* +0x1FE to the target, world units */
  int startHeight;           /* +0x202 pos.y when the waypoint began */
  Vec3i aimPoint;            /* +0x206 the attack's ground target or the waypoint */
  int finalDistance;         /* +0x212 AiAircraft_flyFinal: to the touchdown + 0x280, negative when past it */
  uint aiFlags;              /* +0x216 4 wheels (take-off, formation), 8 afterburner, 0x40 follows the terrain, 2, 0x10, 0x20, 0x100 */
  int decoyIn;               /* +0x21A steps until it drops decoys against threat (0x41D5D0, guess) */
  int searchIn;              /* +0x21E steps to the next AiAircraft_findTarget (0xA0 combat, 0x70 attack, 0x100 a Kh-29 waypoint) */
  byte unknown222[0x4];      /* +0x222 */
  int radarIn;               /* +0x226 steps to the next radar check */
  int lockTime;              /* +0x22A the radar lock's age in steps; launch above 0x20; while not 0 slot +0x3C gives target (it
                                guides radar missiles) */
  int missileTime;           /* +0x22E its own missile's time of flight left (0x70..0x3C0); -1 one step after */
  struct AiRadarMode *radarMode; /* +0x232 an entry of g_aiRadarModes (0x47BB00), chosen by findTarget and launchAirMissile */
  int shots;                 /* +0x236 rounds or stores to use at the waypoint (guess) */
  int targetFlags;           /* +0x23A the flags a ground target must have (with 0x808): 0x100 anti-radar, 0x200 ships */
  uint taskMask;             /* +0x23E 1 << its flight group's task */
  int mode;                  /* +0x242 index into g_aiModes */
  int countdown246;          /* +0x246 only ever cleared; while > 0 the step skips the AI */
  ObjectRef target;          /* +0x24A */
  ObjectRef target2;         /* +0x24E */
  ObjectRef threat;          /* +0x252 a missile that goes for it */
} AiAircraft;

/* The aircraft the player flies (vtable 0x45E0E8, the only instance g_playerAircraft at 0x481D50),
   at least 0x33E bytes. Classes between: SimObject <- 0x45E760 <- Aircraft <- 0x45E500 <- PlayerAircraft. */
typedef struct PlayerAircraft {
  Aircraft base;             /* +0x00 vtable 0x45E500 (PlayerAircraftBase) in between, then 0x45E0E8 */
  byte unknown182[0x30];     /* +0x182 */
  int bank;                  /* +0x1B2 angle of axis[1] (0x4000 = a full turn; the autopilot holds it) */
  int pitch;                 /* +0x1B6 angle of the nose up (the autopilot holds it) */
  int heightAboveGround;     /* +0x1BA altitude - groundHeight */
  int groundHeight;          /* +0x1BE TerrainHeight a little ahead of the nose >> 5, again every 8..32 steps */
  int smoothedAltitude;      /* +0x1C2 follows altitude by 1/32 every step */
  byte unknown1C6[0x12];     /* +0x1C6 */
  int regime;                /* +0x1D8 which of g_fmRegimes runs: 0 on the ground, ... (see docs engine.md) */
  int alphaTarget;           /* +0x1DC the angle of attack the pitch control asks for */
  byte unknown1E0[0xC];      /* +0x1E0 */
  int alphaRate;             /* +0x1EC alpha moves by alphaRate >> 4 a step towards alphaTarget */
  int unknown1F0;            /* +0x1F0 PlayerAircraft_updatePose: the wanted beta correction, clamped; Navigation_holdCourse adds it to the rudder trim. int: a byte array, the C took its address (phase 5, 2026-12-14) */
  int speedFine;             /* +0x1F4 speed << 14: changes by (accel - g * nose up) every flight-model step */
  byte unknown1F8[0x6];      /* +0x1F8 */
  Vec3s fmStep;              /* +0x1FE added to fmPos in every flight-model step: velocity, 1/32 unit per 1/128 s (guess) */
  byte unknown204[0xC];      /* +0x204 */
  Vec3i fmPos;               /* +0x210 the flight model's position, 1/32 world unit (fmPoseFine.pos = fmPos >> 2) */
  Pose fmPose;               /* +0x21C the flight model's pose (slot +0x48 returns it) */
  byte unknown23A[0x1E];     /* +0x23A */
  Pose fmDrawn;              /* +0x258 fmPose moved ahead by PlayerAircraft_predictDrawn */
  PoseFine fmPoseFine;       /* +0x276 (slot +0x4C returns it) */
  byte unknown2A6[0x30];     /* +0x2A6 */
  Pose bodyAxes;             /* +0x2D6 the body in the flight path's frame: turned by beta and alpha (thrust goes along it) */
  Vec3s accel;               /* +0x2F4 in the aircraft's frame: x (along the nose) goes into speedFine with gravity (thrust - drag? guess) */
  byte unknown2FA[0x6];      /* +0x2FA FUN_00404aa2 writes accel through the axes at +0x2D6 here */
  int altitude;              /* +0x300 pose.pos.y >> 5, 1..23000 */
  int airDensity;            /* +0x304 from Atmosphere_at at altitude (guess) */
  int dynamicPressure;       /* +0x308 airDensity * speed * speed / 2 (guess for the meaning) */
  int qScaled;               /* +0x30C dynamicPressure >> 5: decides the regime (below 0xE1: regime 2) */
  int qControl;              /* +0x310 the same, doubled under a flag of 0x4820E0 */
  int thrust;                /* +0x314 along bodyAxes into accel (guess) */
  int qArea;                 /* +0x318 dynamicPressure * a constant (wing area?) */
  int qPerMass;              /* +0x31C (qArea / mass << 5) / 0x9C: lift and drag coefficients are multiplied by it */
  int qPerMass4;             /* +0x320 qPerMass << 2 */
  int massFine;              /* +0x324 mass << 12: a released weapon takes WeaponType.mass * 0x400 off (so mass is in 4 kg); also less every step (fuel?) */
  int mass;                  /* +0x328 massFine >> 12, in 4 kg; forces are divided by it */
  byte unknown32C[0xE];      /* +0x32C */
  int slip;                  /* +0x33A the angle of the sideways acceleration against the normal one (14 bits, from +0x2FA): the slip balls */
} PlayerAircraft;

/* ---- Weapons in flight and effects (docs: su27-flanker-c docs/weapons.md). Each starts with the MovingObject
   part (SimObject + createdClock, as Aircraft). Velocities "fine" are velocity << 14; gravity takes 0x4E7A
   off the fine y every 1/16 s step: 1.226 * 0.5 m/s * 16 = 9.81 m/s^2. ---- */

/* A shell or a rocket (Projectile_construct 0x450B90, vtable 0x45EBB0, class 0x300F), 0xC2 bytes. */
typedef struct Projectile {
  SimObject base;            /* +0x00 */
  int createdClock;          /* +0xA2 */
  int lifetime;              /* +0xA6 1/16 s steps left: 0x90 (9 s), then it goes off */
  Vec3i velocityFine;        /* +0xAA */
  WeaponType *weapon;        /* +0xB6 */
  Collision collision;       /* +0xBA flags 0xE, countdown 2 (the player's shells: flags 0xF, the terrain too) */
  short shooterId;           /* +0xC0 */
} Projectile;

/* A bomb (Bomb_construct 0x413AB0, vtable 0x45E1E8, class 0x3008), 0xDE bytes. It flies along a computed
   curve: horizontally along direction, slowing by deceleration, vertically falling towards terminalVy. */
typedef struct Bomb {
  SimObject base;            /* +0x00 */
  int createdClock;          /* +0xA2 */
  short state;               /* +0xA6 0 falling, 1 under its parachute (PB-250, BetAB-500), 2 BetAB-500's rocket (guess); drawn */
  Vec3s direction;           /* +0xA8 horizontal: the shooter's nose, or towards the target */
  int vyFine;                /* +0xAE velocity.y << 14 */
  WeaponType *weapon;        /* +0xB2 */
  int terminalVy;            /* +0xB6 velocity.y it falls at the most: -100, -70 under a parachute */
  int pitchRate;             /* +0xBA 0x33 (0x66 under a parachute): how fast the nose turns to the velocity */
  int deceleration;          /* +0xBE horizontal; 0x9CF, or with a target the one that brings it there */
  int horizontalSpeed;       /* +0xC2 at the release */
  int age;                   /* +0xC6 1/16 s steps since the release */
  int slowSteps;             /* +0xCA steps until the horizontal motion stops (then it points straight down) */
  int releaseX;              /* +0xCE */
  int releaseZ;              /* +0xD2 */
  Collision collision;       /* +0xD6 flags 3, countdown 0x10 */
  short shooterId;           /* +0xDC */
} Bomb;

/* A missile (Missile_construct 0x41F080, vtable 0x45E4B0, class 0x3007), 0xD0 bytes. */
typedef struct Missile {
  SimObject base;            /* +0x00 kind = weapon->pylonKind; 0x49 after it went off (smoke, it stays a while) */
  int createdClock;          /* +0xA2 */
  int age;                   /* +0xA6 1/16 s steps since the launch; it goes off at weapon->u.missile.flightTime */
  int terrainIn;             /* +0xAA steps until it looks at the terrain ahead again (guidance 0x100) */
  ushort state;              /* +0xAE 1 went for the sun (infrared), 2 lost its guidance: flies straight (also Missile_receive),
                                4 the target is still to be warned (a message 7 within 12 km), 8 went off, 0x10 no target */
  ObjectRef target;          /* +0xB0 */
  ObjectRef owner;           /* +0xB4 the launcher, or who guides it */
  int targetDistance;        /* +0xB8 at the launch */
  int holdHeight;            /* +0xBC world units: the height a cruise missile holds (guidance 8) */
  Collision collision;       /* +0xC0 flags weapon->u.missile.collisionFlags, countdown 0x10 */
  WeaponType *weapon;        /* +0xC6 */
  MotorStep *motor;          /* +0xCA the entry of the motor table for age */
  short shooterId;           /* +0xCE */
} Missile;

/* Smoke, fire, debris, splashes (Effect_construct* 0x4325E0.., vtable 0x45E670, class 0x3010), 0xC2 bytes.
   Made by Explode; the kind (0x104..0x136) chooses the picture. */
typedef struct Effect {
  SimObject base;            /* +0x00 */
  int createdClock;          /* +0xA2 */
  int age;                   /* +0xA6 1/16 s steps; drawn (slot +0x38) */
  int lifetime;              /* +0xAA steps, then it is removed */
  int scale;                 /* +0xAE 0x4000 = 1: the drawn axes are scaled by it; 0 not scaled */
  int drag;                  /* +0xB2 the fine velocity loses a part (through 0x408526, a fixed-point product?) every step;
                                0 only gravity; below 0 it does not move */
  Vec3i velocityFine;        /* +0xB6 */
} Effect;

/* ---- More classes of the simulation and the streams (2026-12-14, docs su27-flanker-c classes.md) ---- */

/* A smoke trail behind an object (Trail_construct 0x401000 / Trail_constructAt 0x401140, vtable 0x45E000,
   class 0x300E), 0x29F bytes (Trail_size; Object_new(0x29F) at every creating call). A ring of points
   relative to its own pose.pos, which Trail_moveOrigin keeps near the object. Trail_init sets flags 0xA000. */
typedef struct Trail {
  SimObject base;            /* +0x00 pose.pos = the object's pos + 8 * its axis[0] (Trail_moveOrigin); axes identity */
  byte flags;                /* +0xA2 1 follows a missile (dropped by Trail_init unless the object is class 0x3007): lets
                                it go when its motor entry's accel < 1; 2 short: drawn with pattern 0xC - (d >> 3) and cut
                                where that reaches 0 (else 0xE - (d >> 4), at least 1); 4 at offset in the object's axes
                                (Trail_constructAt; Trail_construct clears it): the object's velocity added, lets it go
                                when its speed < 10 or > 0x294 */
  byte widthShift;           /* +0xA3 the ribbon's half-width is (width + age + along) >> widthShift */
  byte colour;               /* +0xA4 to ShadeColourFlat: 0xF and 7 -> 0xF0F, 0xC -> 0xE04, 9 -> 0xE01, 8 -> 0xB0F, else as is */
  Vec3s offset;              /* +0xA5 Trail_constructAt's offset >> 3, in the object's axes (flag 4) */
  int steps;                 /* +0xAB 0xFFFE from Trail_init, +1 every step while it follows the object (a new point when
                                & 3 == 0); not drawn at 0. With flag 1 still 0xFFFE = no point yet: it waits for the motor.
                                Trail_step compares it with 0x70, which it never reaches from 0xFFFE (guess: dead) */
  int age;                   /* +0xAF steps since it lost its object; finished past 0xEF; added to the drawn width */
  int width;                 /* +0xB3 the starting half-width (before >> widthShift) */
  ObjectRef object;          /* +0xB7 what it follows; cleared to let it go (Trail_step, the T key, Engine_burning at 900) */
  short head;                /* +0xBB the newest point (counts down 0x27..0, wraps to 0x27); head == tail: empty */
  short tail;                /* +0xBD the oldest point; moved by Trail_draw where the width passes 0xEF */
  Vec3s points[80];          /* +0xBF (object pos - own pos) >> 3; the ring uses only 0..0x27 (40), all 80 are constructed */
} Trail;

/* The thrust and drag of an EjectionSeat (EjectionSeat.motion): 0x465718 the seat {0x18862, 17, 0x6F},
   0x465728 the parachute {0x310C4, 4, 0x9CF}; the two lie 0x10 bytes apart, the rest zero. */
typedef struct EjectionMotion {
  int thrust;                /* +0 added along the seat's axis[1] (up) to velocityFine every step of phase 1 (MulFrac14L) */
  int rocketSteps;           /* +4 phase 1 lasts while age < this */
  short drag;                /* +8 phase 3: velocityFine loses velocityFine * drag >> 14 every step */
} EjectionMotion;

/* The ejection seat and the parachute (EjectionSeat_construct 0x440B80 from Eject, vtable 0x45E808, class 0x3017),
   0xBD bytes (SimObject_new(0xBD) in Eject and CreateObjectOfClass). Kind 10 the seat, 0x11 the parachute. */
typedef struct EjectionSeat {
  SimObject base;            /* +0x00 flags | 0x30 for the player or the view's subject (0x10: no 0x3C0-step limit) */
  int createdClock;          /* +0xA2 (MovingObject_construct) */
  ushort state;              /* +0xA6 drawn (EjectionSeat_drawState); bit 1: the parachute is still to come (the seat 1,
                                the parachute 0); cleared when Eject(this, 0x11) makes it */
  byte phase;                /* +0xA8 1 rocket, 2 ballistic until falling, 3 drag and its up axis turned against the
                                velocity, 4 at rest (EjectionSeat_step returns at once) */
  int age;                   /* +0xA9 1/16 s steps; does not advance in phase 2; drawn; finished past 0x3C0 without flag 0x10 */
  Vec3i velocityFine;        /* +0xAD velocity << 14; gravity takes 0x4E7A off y every step; velocity = it >> 14 */
  EjectionMotion *motion;    /* +0xB9 0x465718 (the seat, also after EjectionSeat_readState) or 0x465728 (the parachute) */
} EjectionSeat;

/* Smoke over a wreck (SmokePlume_construct 0x454A37 / SmokePlume_constructAt 0x454B08, vtable 0x45EC58,
   class 0x300D; the name a guess), 0xAC bytes (SmokePlume_size; Object_new(0xAC) at both creating calls).
   Flags 0x2000 (step only). */
typedef struct SmokePlume {
  SimObject base;            /* +0x00 pose.pos set by SmokePlume_constructAt (drawn there when it has no object) */
  ObjectRef object;          /* +0xA2 what it rises from (SmokePlume_construct); none from SmokePlume_constructAt.
                                SmokePlume_step: finished when it loses flag 0x8000, without one after 0x12C0 steps */
  short size;                /* +0xA6 the given size >> 2 (the kind's half length; or its radius << 5): drawn only while
                                the camera depth >> 8 is at most this; scales the puffs */
  int age;                   /* +0xA8 1/16 s steps, +1 every step; below 0 not drawn (a delay: SmokePlume_constructAt -0x80);
                                the number of puffs counts down from it in SmokePlume_draw (guess) */
} SmokePlume;

/* The base of the streams (vtable 0x45E650: +0 the deleting destructor, the rest purecall; slots: +4 is open,
   +8 read(to, n), +0xC write(from, n), +0x10 seek(position), +0x14 tell, +0x18 at the end), 8 bytes. */
typedef struct Stream {
  struct StreamVtbl *vtable; /* +0x00 */
  void *blockMap;            /* +0x04 freed by Stream_destruct; made by Stream_makeBlockMap (a 0x10-byte header and a 0xC-byte
                                node), only with FileStream_construct's 4th argument, always 0: so always NULL (guess) */
} Stream;

/* A file (FileStream_open 0x432050 -> FileStream_construct 0x4320D0, vtable 0x45E630), 0x1C bytes
   (OperatorNew(0x1C) in FileStream_open). */
typedef struct FileStream {
  Stream base;               /* +0x00 */
  uint mode;                 /* +0x08 FileStream_open's mode (1 read, 2 write, 3 both, 4 keep the name); 0 closed or failed
                                (FileStream_isOpen returns it; FileStream_seek clears it when SetFilePointer fails) */
  int position;              /* +0x0C bytes; moved by read, write and seek */
  int size;                  /* +0x10 GetFileSize at the open; grows with write */
  void *handle;              /* +0x14 CreateFileA; INVALID_HANDLE_VALUE (-1) when closed */
  char *name;                /* +0x18 a copy of the name with mode & 4 (no caller passes it), else NULL; freed by the destructor */
} FileStream;

/* A whole file in memory, read only (MemoryStream_open 0x44CA50, vtable 0x45EB78), 0x18 bytes (OperatorNew(0x18)
   in OpenFlight and NetSession_connect; LoadSettings and MapBlock_load hold one in an int[6] local). */
typedef struct MemoryStream {
  Stream base;               /* +0x00 */
  byte *data;                /* +0x08 LoadDataFile's buffer; NULL when there is no file; freed by the destructor */
  uint size;                 /* +0x0C bytes; 0 no file (MemoryStream_isOpen returns it) */
  uint position;             /* +0x10 MemoryStream_seek sets it without a check */
  int error;                 /* +0x14 0; MemoryStream_read sets 1 at the end, 2 when short; MemoryStream_atEnd returns it */
} MemoryStream;

/* DroppedStore (class 0x3016, vtable 0x45E6C0, DroppedStore_constructEmpty 0x432DB0) adds no fields: it is an Effect
   (0xC2 bytes) with its own vtable. Its size slot is Effect_size (0x45E6C8 -> 0x433110, 0xC2), SimObject_new(0xC2)
   makes it in Stations_jettison and CreateObjectOfClass, DroppedStore_constructEmpty only calls Effect_constructEmpty
   and sets the vtable, and DroppedStore_destruct only MovingObject_destruct. No struct; its methods take Effect *. */

/* The network game and the recordings (docs/network.md of the decompilation project). */

/* An aircraft of another player, or any aircraft of a played track: made by CreateObjectOfClass for the
   classes 0x3005/0x3006 when its state arrives (RemoteAircraft_construct 0x4412F0, vtable 0x45E858,
   class 0x3002), 0x1C4 bytes. It has no flight model: it follows the received states (dead reckoning). */
typedef struct RemoteAircraft {
  Aircraft base;             /* +0x00 */
  int lagSteps;              /* +0x182 how old the state was when it arrived: g_netSession.lagSteps (1/16 s steps) */
  Vec3i statePos;            /* +0x186 the received position (world units) */
  Vec3s stateVelocity;       /* +0x192 the received velocity (1/8 unit per flight-model step) */
  Vec3s stateAxis0;          /* +0x198 the received axes 0 (nose) and 1 (up), from heading, pitch and roll */
  Vec3s stateAxis1;          /* +0x19E */
  Vec3i stateAxis0Fine;      /* +0x1A4 the same, 0x20000 = 1 */
  Vec3i stateAxis1Fine;      /* +0x1B0 */
  int atmosphereCountdown;   /* +0x1BC steps until Atmosphere_at again (every 16): mach */
  int stepsSinceState;       /* +0x1C0 1/16 s steps since the last state; after 160 (10 s) it is removed */
} RemoteAircraft;

/* One of the 16 players of NetTransport, 0xA4 bytes. */
typedef struct NetPeer {
  int active;                /* +0x00 */
  int lost;                  /* +0x04 no answer: it is dropped */
  uint lastHeard;            /* +0x08 timeGetTime of its last packet */
  void *unacked;             /* +0x0C the list of its reliable packets not acknowledged yet (0x12-byte items, sent again
                                each second, 50 times at most) */
  byte address[0x10];        /* +0x10 sockaddr (IPX or IP) */
  int unackedCount;          /* +0x20 (more than 199: dropped) */
  uint seen[32];             /* +0x24 a bit per sequence number received (1..0x3FF), so a packet sent twice is read once */
} NetPeer;

/* The UDP (TCP/IP) or IPX transport of the network game (NetTransport_construct 0x447890, vtable 0x45EAF0: open,
   close, ownPlayer, lastSender, newPacket, receive, send, unackedCount, isActive), 0xA86 bytes. Every packet has a
   12-byte NetPacketHead. */
typedef struct NetTransport {
  struct NetTransportVtbl *vtable; /* +0x00 */
  int ownPlayer;             /* +0x04 0 the host, 1..15 the others (from the host's table, kind 3) */
  int lastSender;            /* +0x08 the player whose data packet came last */
  int isHost;                /* +0x0C */
  int closed;                /* +0x10 */
  uint socket;               /* +0x14 */
  byte ownAddress[0x10];     /* +0x18 */
  byte fromAddress[0x10];    /* +0x28 the address of the packet received or to send to */
  char **hostAddresses;      /* +0x38 gethostbyname of the own computer: a packet from one of them is the own one */
  int useTcpIp;              /* +0x3C 1 UDP port 10325 (0x2855), 0 IPX socket 0x4565 + g_netSettings.ipxSocket */
  int addressLength;         /* +0x40 0x10 or 0xE */
  ushort nextSeq;            /* +0x44 1..0x3FF, the sequence number of the next reliable packet */
  NetPeer peers[16];         /* +0x46 */
} NetTransport;

/* The head of every packet of NetTransport, 12 bytes; the data (a StateBuffer's bytes) follows. */
typedef struct NetPacketHead {
  byte magic;                /* +0x0 0xAB */
  byte reliable;             /* +0x1 1: acknowledged by kind 1, sent again until then */
  byte kind;                 /* +0x2 0 data, 1 acknowledgement (seq), 2 a player asks to join, 3 the host's table of
                                players (16 x (active, address)), 4 a player left (int player) */
  ushort seq;                /* +0x3 */
  byte sendCount;            /* +0x5 to how many players it is still pending */
  ushort checksum;           /* +0x6 Checksum16 of the data after the head (0 when there is none) */
  ushort size;               /* +0x8 the whole packet */
  ushort sizeNot;            /* +0xA ~size */
} NetPacketHead;

/* g_netSession (0x482860, NetSession_construct 0x430D10), 0x35 bytes: the game's side of the network game, also
   used to play the packets of a recorded network game. */
typedef struct NetSession {
  byte flags;                /* +0x00 1 network on, 2 the host, 4 running (all synchronised: control 0xD), 8 playing a
                                recorded network game, 0x10 the mission is there, 0x20 its start was played, 0x40 send
                                every changed object now */
  byte joinState[16];        /* +0x01 by player (1..15), the host's: 1 asked (control 2), 2 got the mission's head and
                                weather (4, 5), 3 got the start (3), 4 got the objects, 5 got the clock and 0xD */
  NetTransport *transport;   /* +0x11 */
  StateBuffer *reliableOut;  /* +0x15 the packets being filled (NetSession_outBuffer), sent by NetSession_send */
  StateBuffer *unreliableOut; /* +0x19 */
  int sender;                /* +0x1D the player whose packet is being read */
  uint lastPing;             /* +0x21 g_simTimeMs of the last control 0x18 */
  int lagSteps;              /* +0x25 lagMs in 1/16 s steps */
  uint sentSteps;            /* +0x29 sentMs in 1/16 s steps */
  int lagMs;                 /* +0x2D the own g_simTimeMs less the packet's */
  uint sentMs;               /* +0x31 the sender's g_simTimeMs when it sent the packet */
} NetSession;

/* The network part of su27.ini (0x4E bytes after its first 0x3A, read by 0x419560), g_netSettings 0x464658; the
   mission editor's dialog "Network play". */
typedef struct NetSettings {
  byte useTcpIp;             /* +0x00 "TCP/IP for Windows"; 0 IPX */
  byte join;                 /* +0x01 0 this computer is the host */
  byte ipxSocket;            /* +0x02 "Select an IPX channel": the socket is 0x4565 + it */
  char callsign[11];         /* +0x03 "Your callsign" ("Remote" before su27.ini is read): the player's aircraft's name and
                                the mission record 0x1E of a recording */
  char host[64];             /* +0x0E "Enter TCP/IP address of your opponent" (a dotted address or a name) */
} NetSettings;

/* A node of g_staticObjects (0x46444C), 8 bytes: AddObject puts there the objects without a flag of 0x86000 (no
   step, no flight model, not another player's), new nodes at the head. */
typedef struct ObjectNode {
  ObjectRef object;          /* +0x00 */
  struct ObjectNode *next;   /* +0x04 */
} ObjectNode;

/* A slot of a stream's vtable called with a buffer and more (read +8, write +0xC; the stream objects of
   Stream_readString), as one local of ReadMission holds it. */
typedef int StreamFn(void *buffer, ...);

/* MapBlock_forEachSlot's callback (MapBlock_pickOldest). */
typedef void MapBlockSlotFn(MapBlockSlot *slot);

#pragma pack(pop)
