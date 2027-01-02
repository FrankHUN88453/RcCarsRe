/* The racers' face pictures and textures (0x4e57d0 .. 0x4e5cf0; src\game\faces.c). */
#ifndef FACES_H
#define FACES_H

#include "csi.h"
#include "tex.h"

int facesLoadSys(void);                                 /* FacesPath *.tga; same-stem mod .csi / .png / .dds overrides */
void facesFree(void);
int facesReload(void);              /* rebuild only: the mods' live reload (the system faces read again) */
const csiPICTURE *faceFind(const char *name);           /* 0x4e5b80(name, 0) */
const csiPICTURE *faceDefault(void);                    /* 0x4e5ae0(0): Face1.tga, else the first one */
int faceSetPlayer(const csiPICTURE *pic);               /* 0x4e5c00: into `*DefaultPlayer` */
int faceSetAI(int index, const csiPICTURE *pic);        /* 0x4e5c70: into `*AIPlayer<index>`, 1 .. 5 */
TEXTURE *faceTexture(int index);                        /* 0x4e5cf0: 0 the player's, 1 .. 5 an AI's */
int faceCount(void);                                    /* 0x4e5d20 */
csiPICTURE *faceCopy(int i, char *name);                /* 0x4e5d30 */

#endif
