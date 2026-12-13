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
