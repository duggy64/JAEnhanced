// g_slice.cpp -- saber slicing
// So far: the player's saber leaves a trail of green lines, passes through anything it can break, and shows the
// triangles of any prop it touches.

#include "g_local.h"
#include "g_slice.h"
#include "../cgame/cg_local.h"
#include "../cgame/cg_media.h"
#include "../qcommon/qfiles.h"

#define SLICE_MAX_TRIS	4096
#define SLICE_MAX_PROPS	16		// how many props one blade can go through at once
#define TRIS 3 // three corners per triangle

static vec3_t	sliceTris[SLICE_MAX_TRIS][3];	// the three corners of every triangle in the last model we loaded
static int		sliceNumTris;

// Reads the triangles from a prop's model file.
static void Slice_LoadMesh( const gentity_t *prop )
{
	static char	loaded[MAX_QPATH];
	char		name[MAX_QPATH] = "";
	md3Header_t	*model;

	if ( !prop->bmodel ) {
		//glass and breakable walls are part of the map, so they have no model file
		gi.GetConfigstring( CS_MODELS + prop->s.modelindex, name, sizeof( name ) );
	}

	if ( !strcmp( name, loaded ) ) {
		//we already have this one
		return;
	}

	Q_strncpyz( loaded, name, sizeof( loaded ) );
	sliceNumTris = 0;

	if ( !name[0] ) {
		return;
	}

	if ( gi.FS_ReadFile( name, (void **)&model ) <= 0 )
	{
		gi.Printf( "Slice_LoadMesh: can't find %s\n", name );
		return;
	}

	if ( model->ident == MD3_IDENT )
	{//a model is made of surfaces, and each one has its own list of corners
		const byte	*data = (byte *)model + model->ofsSurfaces;

		for (int i = 0; i < model->numSurfaces; i++ )
		{
			const md3Surface_t		*surf = (md3Surface_t *)data;
			const md3Triangle_t		*tri = (md3Triangle_t *)( data + surf->ofsTriangles );
			const md3XyzNormal_t	*vert = (md3XyzNormal_t *)( data + surf->ofsXyzNormals );

			for (int j = 0; j < surf->numTriangles && sliceNumTris < SLICE_MAX_TRIS; j++, sliceNumTris++ )
			{
				for (int k = 0; k < TRIS * 3; k++ ) {
					//three corners, each with an x, y and z
					sliceTris[sliceNumTris][k/TRIS][k%TRIS] = vert[tri[j].indexes[k/TRIS]].xyz[k%TRIS] * MD3_XYZ_SCALE;
				}
			}
			data += surf->ofsEnd;
		}
	}
	gi.FS_FreeFile( model );
	gi.Printf( "Slice_LoadMesh: %s, %d triangles\n", name, sliceNumTris );
}

// For testing: draws those triangles over the prop as yellow lines, for this frame only.
static void Slice_ShowMesh( const gentity_t *prop )
{
	const centity_t	*cent = &cg_entities[prop->s.number];
	refEntity_t		line;
	vec3_t			corner[TRIS];

	memset( &line, 0, sizeof( line ) );
	line.reType = RT_LINE;
	line.radius = 0.25f;
	line.customShader = cgs.media.whiteShader;
	line.shaderRGBA[0] = line.shaderRGBA[1] = line.shaderRGBA[3] = 255;

	// turned and scaled the same way the game does it when it draws the prop
	AnglesToAxis( cent->lerpAngles, line.axis );
	VectorCopy( prop->s.modelScale, line.modelScale );
	ScaleModelAxis( &line );

	for (int i = 0; i < sliceNumTris && i < 500; i++ )
	{//that's up to 1500 lines, and the game can only draw 2047 things at once
		for (int j = 0; j < 3; j++ )
		{
			VectorCopy( cent->lerpOrigin, corner[j] );
			for (int k = 0; k < 3; k++ ) {
				VectorMA( corner[j], sliceTris[i][j][k], line.axis[k], corner[j] );
			}
		}
		for (int j = 0; j < 3; j++ )
		{
			VectorCopy( corner[j], line.origin );
			VectorCopy( corner[(j+1)%3], line.oldorigin );
			cgi_R_AddRefEntityToScene( &line );
		}
	}
}

// Called every time a blade is drawn. Draws a line along it that stays for half a second.
void G_SliceDrawnBlade( gentity_t *ent, int saberNum, int bladeNum )
{
	if ( ent != player || cg.frametime <= 0 ) {
		//only the player's saber, and no new lines while the game is paused
		return;
	}

	bladeInfo_t	*blade = &ent->client->ps.saber[saberNum].blade[bladeNum];
	vec3_t		tip;

	VectorMA( blade->muzzlePoint, blade->length, blade->muzzleDir, tip );
	CG_TestLine( blade->muzzlePoint, tip, 500, 0x00ff00, 1 );
}

// Called when the game has just checked what the blade runs into, to cut it short there. As long as that's something a
// saber can break, check again as if it wasn't there.
void G_SlicePassThrough(gentity_t* ent, trace_t* trace, const vec3_t start, const vec3_t end, int mask)
{
	static int	shown;
	gentity_t* passed[SLICE_MAX_PROPS];
	int			contents[SLICE_MAX_PROPS];
	int			count = 0;

	if (trace->fraction >= 1.0f || trace->entityNum < 0 || trace->entityNum >= ENTITYNUM_WORLD) {
		return;
	}

	while (ent == player && count < SLICE_MAX_PROPS && trace->entityNum < ENTITYNUM_WORLD)
	{//hit something, and it's not the map itself
		gentity_t* hit = &g_entities[trace->entityNum];
		qboolean alreadyPassed = qfalse;

		if (hit->client || !hit->takedamage || !hit->e_DieFunc || (hit->flags & FL_DMG_BY_HEAVY_WEAP_ONLY)) {
			//a door, a character, or too tough for a saber
			break;
		}

		if (hit->contents == 0) {
			//the prop was already passed or has no collision contents
			break;
		}

		for (int i = 0; i < count; i++)
		{
			if (passed[i] == hit)
			{
				alreadyPassed = qtrue;
				break;
			}
		}

		if (shown != cg.clientFrame)
		{//one prop per frame is enough
			shown = cg.clientFrame;
			Slice_LoadMesh(hit);
			Slice_ShowMesh(hit);
		}

		passed[count] = hit;
		contents[count] = hit->contents;
		count++;
		hit->contents = 0;		// the game's check skips anything with no contents
		gi.trace(trace, start, NULL, NULL, end, ent->s.number, mask, (EG2_Collision)0, 0);
	}

	while (count > 0)
	{//put them back the way they were
		count--;
		passed[count]->contents = contents[count];
	}
}

// Empty for now. The other files still call these, so they have to exist.
void G_SliceInit( void ) {}
void G_SliceTrackContacts( gentity_t *ent, int saberNum, int bladeNum, float damage, const vec3_t blockedAt ) {}
