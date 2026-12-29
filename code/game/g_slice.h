#ifndef __G_SLICE_H__
#define __G_SLICE_H__

#include "g_local.h"

void	G_SliceInit( void );
void	G_SliceDrawnBlade( gentity_t *ent, int saberNum, int bladeNum );
void	G_SlicePassThrough( gentity_t *ent, trace_t *trace, const vec3_t start, const vec3_t end, int mask );
void	G_SliceTrackContacts( gentity_t *ent, int saberNum, int bladeNum, float damage, const vec3_t blockedAt );

#endif	// __G_SLICE_H__