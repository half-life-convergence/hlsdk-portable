/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "nodes.h"
#include "player.h"
#include "gamerules.h"

#define	CROWBAR_BODYHIT_VOLUME 128
#define	CROWBAR_WALLHIT_VOLUME 512

LINK_ENTITY_TO_CLASS( weapon_crowbar, CCrowbar )

enum crowbar_e
{
	CROWBAR_IDLE = 0,
	CROWBAR_DRAW,
	CROWBAR_HOLSTER,
	CROWBAR_ATTACK1HIT,
	CROWBAR_ATTACK1MISS,
	CROWBAR_ATTACK2MISS,
	CROWBAR_ATTACK2HIT,
	CROWBAR_ATTACK3MISS,
#if !CROWBAR_IDLE_ANIM	
	CROWBAR_ATTACK3HIT
#else
	CROWBAR_ATTACK3HIT,
	CROWBAR_IDLE2,
	CROWBAR_IDLE3
#endif
};

void CCrowbar::Spawn()
{
	Precache();
	m_iId = WEAPON_CROWBAR;
	SET_MODEL( ENT( pev ), "models/w_crowbar.mdl" );
	m_iClip = -1;

	FallInit();// get ready to fall down.
}

void CCrowbar::Precache( void )
{
	PRECACHE_MODEL( "models/v_crowbar.mdl" );
	PRECACHE_MODEL( "models/w_crowbar.mdl" );
	PRECACHE_MODEL( "models/p_crowbar.mdl" );
	PRECACHE_SOUND( "weapons/cbar_hit1.wav" );
	PRECACHE_SOUND( "weapons/cbar_hit2.wav" );
	PRECACHE_SOUND( "weapons/cbar_hitbod1.wav" );
	PRECACHE_SOUND( "weapons/cbar_hitbod2.wav" );
	PRECACHE_SOUND( "weapons/cbar_hitbod3.wav" );
	PRECACHE_SOUND( "weapons/cbar_miss1.wav" );

	m_usCrowbar = PRECACHE_EVENT( 1, "events/crowbar.sc" );
}

int CCrowbar::GetItemInfo( ItemInfo *p )
{
	p->pszName = STRING( pev->classname );
	p->pszAmmo1 = NULL;
	p->iMaxAmmo1 = -1;
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = WEAPON_NOCLIP;
	p->iSlot = 0;
	p->iPosition = 0;
	p->iId = WEAPON_CROWBAR;
	p->iWeight = CROWBAR_WEIGHT;
	return 1;
}

int CCrowbar::AddToPlayer( CBasePlayer *pPlayer )
{
	if( CBasePlayerWeapon::AddToPlayer( pPlayer ) )
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgWeapPickup, NULL, pPlayer->pev );
			WRITE_BYTE( m_iId );
		MESSAGE_END();
		return TRUE;
	}
	return FALSE;
}

BOOL CCrowbar::Deploy()
{
	return DefaultDeploy( "models/v_crowbar.mdl", "models/p_crowbar.mdl", CROWBAR_DRAW, "crowbar" );
}

void CCrowbar::Holster( int skiplocal /* = 0 */ )
{
	m_pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + 0.5f;
	SendWeaponAnim( CROWBAR_HOLSTER );
}

void FindHullIntersection( const Vector &vecSrc, TraceResult &tr, float *mins, float *maxs, edict_t *pEntity )
{
	int		i, j, k;
	float		distance;
	float		*minmaxs[2] = {mins, maxs};
	TraceResult	tmpTrace;
	Vector		vecHullEnd = tr.vecEndPos;
	Vector		vecEnd;

	distance = 1e6f;

	vecHullEnd = vecSrc + ( ( vecHullEnd - vecSrc ) * 2.0f );
	UTIL_TraceLine( vecSrc, vecHullEnd, dont_ignore_monsters, pEntity, &tmpTrace );
	if( tmpTrace.flFraction < 1.0f )
	{
		tr = tmpTrace;
		return;
	}

	for( i = 0; i < 2; i++ )
	{
		for( j = 0; j < 2; j++ )
		{
			for( k = 0; k < 2; k++ )
			{
				vecEnd.x = vecHullEnd.x + minmaxs[i][0];
				vecEnd.y = vecHullEnd.y + minmaxs[j][1];
				vecEnd.z = vecHullEnd.z + minmaxs[k][2];

				UTIL_TraceLine( vecSrc, vecEnd, dont_ignore_monsters, pEntity, &tmpTrace );
				if( tmpTrace.flFraction < 1.0f )
				{
					float thisDistance = ( tmpTrace.vecEndPos - vecSrc ).Length();
					if( thisDistance < distance )
					{
						tr = tmpTrace;
						distance = thisDistance;
					}
				}
			}
		}
	}
}

void CCrowbar::PrimaryAttack()
{
	// VR: the crowbar is swung by hand instead (VR_Melee)
	if( VR_PhysicalMelee() )
		return;

	if( !Swing( 1 ) )
	{
#if !CLIENT_DLL
		SetThink( &CCrowbar::SwingAgain );
		pev->nextthink = gpGlobals->time + 0.1f;
#endif
	}
}

void CCrowbar::Smack()
{
	DecalGunshot( &m_trHit, BULLET_PLAYER_CROWBAR );
}

void CCrowbar::SwingAgain( void )
{
	Swing( 0 );
}

int CCrowbar::Swing( int fFirst )
{
	int fDidHit = FALSE;

	TraceResult tr;

	UTIL_MakeVectors( m_pPlayer->pev->v_angle );
	Vector vecSrc = m_pPlayer->GetGunPosition();
	Vector vecEnd = vecSrc + gpGlobals->v_forward * 32.0f;

	UTIL_TraceLine( vecSrc, vecEnd, dont_ignore_monsters, ENT( m_pPlayer->pev ), &tr );

#if !CLIENT_DLL
	if( tr.flFraction >= 1.0f )
	{
		UTIL_TraceHull( vecSrc, vecEnd, dont_ignore_monsters, head_hull, ENT( m_pPlayer->pev ), &tr );
		if( tr.flFraction < 1.0f )
		{
			// Calculate the point of intersection of the line (or hull) and the object we hit
			// This is and approximation of the "best" intersection
			CBaseEntity *pHit = CBaseEntity::Instance( tr.pHit );
			if( !pHit || pHit->IsBSPModel() )
				FindHullIntersection( vecSrc, tr, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX, m_pPlayer->edict() );
			vecEnd = tr.vecEndPos;	// This is the point on the actual surface (the hull could have hit space)
		}
	}
#endif
	if( fFirst )
	{
		PLAYBACK_EVENT_FULL( FEV_NOTHOST, m_pPlayer->edict(), m_usCrowbar, 
		0.0f, g_vecZero, g_vecZero, 0, 0, 0,
		0, 0, 0 );
	}

	if( tr.flFraction >= 1.0f )
	{
		if( fFirst )
		{
			// miss
			m_flNextPrimaryAttack = GetNextAttackDelay( 0.5 );
#if CROWBAR_IDLE_ANIM
			m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + UTIL_SharedRandomFloat( m_pPlayer->random_seed, 10, 15 );
#endif
			// player "shoot" animation
			m_pPlayer->SetAnimation( PLAYER_ATTACK1 );
		}
	}
	else
	{
		switch( ( ( m_iSwing++ ) % 2 ) + 1 )
		{
		case 0:
			SendWeaponAnim( CROWBAR_ATTACK1HIT );
			break;
		case 1:
			SendWeaponAnim( CROWBAR_ATTACK2HIT );
			break;
		case 2:
			SendWeaponAnim( CROWBAR_ATTACK3HIT );
			break;
		}

		// player "shoot" animation
		m_pPlayer->SetAnimation( PLAYER_ATTACK1 );

#if !CLIENT_DLL
		// hit
		fDidHit = TRUE;
		CBaseEntity *pEntity = CBaseEntity::Instance( tr.pHit );

		// play thwack, smack, or dong sound
                float flVol = 1.0f;
                int fHitWorld = TRUE;

		if( pEntity )
		{
			ClearMultiDamage();
			// If building with the clientside weapon prediction system,
			// UTIL_WeaponTimeBase() is always 0 and m_flNextPrimaryAttack is >= -1.0f, thus making
			// m_flNextPrimaryAttack + 1 < UTIL_WeaponTimeBase() always evaluate to false.
#if CLIENT_WEAPONS
			if( ( m_flNextPrimaryAttack + 1.0f == UTIL_WeaponTimeBase() ) || g_pGameRules->IsMultiplayer() )
#else
			if( ( m_flNextPrimaryAttack + 1.0f < UTIL_WeaponTimeBase() ) || g_pGameRules->IsMultiplayer() )
#endif
			{
				// first swing does full damage
				pEntity->TraceAttack( m_pPlayer->pev, gSkillData.plrDmgCrowbar, gpGlobals->v_forward, &tr, DMG_CLUB ); 
			}
			else
			{
				// subsequent swings do half
				pEntity->TraceAttack( m_pPlayer->pev, gSkillData.plrDmgCrowbar * 0.5f, gpGlobals->v_forward, &tr, DMG_CLUB ); 
			}
			ApplyMultiDamage( m_pPlayer->pev, m_pPlayer->pev );

			if( pEntity->Classify() != CLASS_NONE && pEntity->Classify() != CLASS_MACHINE )
			{
				// play thwack or smack sound
				switch( RANDOM_LONG( 0, 2 ) )
				{
				case 0:
					EMIT_SOUND( ENT( m_pPlayer->pev ), CHAN_ITEM, "weapons/cbar_hitbod1.wav", 1.0f, ATTN_NORM );
					break;
				case 1:
					EMIT_SOUND( ENT( m_pPlayer->pev ), CHAN_ITEM, "weapons/cbar_hitbod2.wav", 1.0f, ATTN_NORM );
					break;
				case 2:
					EMIT_SOUND( ENT( m_pPlayer->pev ), CHAN_ITEM, "weapons/cbar_hitbod3.wav", 1.0f, ATTN_NORM );
					break;
				}

				m_pPlayer->m_iWeaponVolume = CROWBAR_BODYHIT_VOLUME;

				if( !pEntity->IsAlive() )
				{
#if CROWBAR_FIX_RAPID_CROWBAR
					m_flNextPrimaryAttack = GetNextAttackDelay(0.25);
#endif
					return TRUE;
				}
				else
					flVol = 0.1f;

				fHitWorld = FALSE;
			}
		}

		// play texture hit sound
		// UNDONE: Calculate the correct point of intersection when we hit with the hull instead of the line

		if( fHitWorld )
		{
			float fvolbar = TEXTURETYPE_PlaySound( &tr, vecSrc, vecSrc + ( vecEnd - vecSrc ) * 2.0f, BULLET_PLAYER_CROWBAR );

			if( g_pGameRules->IsMultiplayer() )
			{
				// override the volume here, cause we don't play texture sounds in multiplayer, 
				// and fvolbar is going to be 0 from the above call.

				fvolbar = 1.0f;
			}

			// also play crowbar strike
			switch( RANDOM_LONG( 0, 1 ) )
			{
			case 0:
				EMIT_SOUND_DYN( ENT( m_pPlayer->pev ), CHAN_ITEM, "weapons/cbar_hit1.wav", fvolbar, ATTN_NORM, 0, 98 + RANDOM_LONG( 0, 3 ) ); 
				break;
			case 1:
				EMIT_SOUND_DYN( ENT( m_pPlayer->pev ), CHAN_ITEM, "weapons/cbar_hit2.wav", fvolbar, ATTN_NORM, 0, 98 + RANDOM_LONG( 0, 3 ) );
				break;
			}

			// delay the decal a bit
			m_trHit = tr;
		}

		m_pPlayer->m_iWeaponVolume = (int)( flVol * CROWBAR_WALLHIT_VOLUME );

		SetThink( &CCrowbar::Smack );
		pev->nextthink = gpGlobals->time + 0.2f;
#endif
#if CROWBAR_DELAY_FIX
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.25f;
#else
		m_flNextPrimaryAttack = GetNextAttackDelay( 0.25f );
#endif
	}
#if CROWBAR_IDLE_ANIM
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + UTIL_SharedRandomFloat( m_pPlayer->random_seed, 10, 15 );
#endif
	return fDidHit;
}

void CCrowbar::ItemPostFrame( void )
{
#if !CLIENT_DLL
	VR_Melee();
#endif
	CBasePlayerWeapon::ItemPostFrame();
}

/*
=====================
CCrowbar::VR_Melee

Half-Life: Convergence VR: the crowbar hits what it's swung into, like
Half-Life: Alyx's melee. The engine's client, in this process, publishes
the end of the held weapon where the controller really holds it (not the
drawn one, which is kept out of walls) relative to the player origin, and
how fast it moves in the play space, as the vr_melee_* cvar values (see
VR_PublishTouch in the engine). Each server frame, while the head moves
faster than vr_melee_speed:

- a live monster within vr_melee_reach of the head's path since the last
  frame or of the shaft (drawn grip to head) is hit first, as long as the
  grip can see it: headcrabs on the floor and zombies a little further
  than they look are hard to meet exactly in VR;
- otherwise the head's path is traced, as long as the drawn grip can see
  the point it hit (nothing is hit through a wall);
- otherwise the shaft, from the drawn grip to the head.

A wall (anything made of brushes, breakables too) needs a real blow: the
head has to drive into its surface at VR_MELEE_WALL_SPEED or faster, and
after a wall hit, come back out of the wall (VR_MELEE_REARM_GAP clear)
before it hits a wall again, so moving or scraping the crowbar against a
wall does nothing.

A hit does the original swing's damage (DMG_CLUB, so crowbar-only
breakables break) scaled by how fast the head moved, VR_MELEE_MIN_SCALE
to VR_MELEE_MAX_SCALE of it, pushed along the swing (VR_MELEE_FULL_SPEED does the original's), with the original
sounds and the dent right away (the original waits for its animation).
The same thing can't be hit again for VR_MELEE_SAME_DELAY, anything else
for VR_MELEE_OTHER_DELAY. The right controller gets a hard knock.
Singleplayer only; only the cvar values are read and the haptic one is
only added to, so nothing is allocated.
=====================
*/
#if !CLIENT_DLL
#define VR_MELEE_POINT       64    // vr_touch_flags: the vr_melee_* point is valid
#define VR_MELEE_KNOCK       32    // vr_touch_haptic: a hard knock in the right hand
#define VR_MELEE_FULL_SPEED  10.0f // metres a second of the head that does the original swing's damage (real swings reach 10-25)
#define VR_MELEE_MIN_SCALE   0.5f
#define VR_MELEE_MAX_SCALE   1.5f
#define VR_MELEE_SAME_DELAY  0.4f  // seconds before the thing just hit can be hit again
#define VR_MELEE_OTHER_DELAY 0.15f // ... or anything else
#define VR_MELEE_MAX_STEP    0.1f  // a longer gap between frames starts over (no path to trace)
#define VR_MELEE_SEE_SLACK   2.0f  // the grip's line to a hit may stop this short of it
#define VR_MELEE_WALL_SPEED  3.0f  // metres a second of the head into a wall's surface to hit it
#define VR_MELEE_REARM_GAP   3.0f  // units the head has to be out of the wall before it hits a wall again
#define VR_MELEE_REACH       8.0f  // vr_melee_reach's default
#define VR_MELEE_SAMPLES     6     // points tried along the path and the shaft for monsters within reach
#define VR_MELEE_MAX_NEAR    32    // monsters looked at around the swing

static struct
{
	Vector  prev; // the head relative to the player, last frame
	float   prev_time;
	BOOL    prev_valid;
	EHANDLE last_hit;
	float   last_hit_time;
	BOOL    swish_down; // the head is over VR_MELEE_SWISH_SPEED: this swing already swished
	float   swish_time;
	BOOL    wall_armed; // the head has been out of the walls since the last wall hit
} g_vrmelee;

// the head of a crowbar waved back and forth easily passes 6-8 m/s (it's far
// out from the wrist), while a real swing measures 10-25
#define VR_MELEE_SWISH_SPEED 13.0f // metres a second of the head that swishes (the original miss sound)...
#define VR_MELEE_SWISH_REARM 5.0f  // ... once, until it slows below this
#define VR_MELEE_SWISH_DELAY 0.5f  // seconds between swishes

// the point of an entity's box (shrunk by the unit the engine pads it with) nearest to p
static float VR_MeleeBoxPoint( const Vector &p, CBaseEntity *e, Vector &nearest )
{
	for( int i = 0; i < 3; i++ )
	{
		float lo = e->pev->absmin[i] + 1.0f, hi = e->pev->absmax[i] - 1.0f;

		if( lo > hi )
			lo = hi = ( e->pev->absmin[i] + e->pev->absmax[i] ) * 0.5f;
		nearest[i] = Q_min( hi, Q_max( lo, p[i] ));
	}
	return ( p - nearest ).Length();
}

/*
VR_MeleeMonster: the live monster nearest to the head's path (from -> head)
or the shaft (grip -> head), within reach, that the grip can see; tr is
filled for its TraceAttack (a real line into it where one meets it, for the
hitgroup and blood, else a generic hit on its box).
*/
static CBaseEntity *VR_MeleeMonster( CBasePlayer *player, const Vector &from, const Vector &head, const Vector &grip, float reach, TraceResult *tr )
{
	CBaseEntity *list[VR_MELEE_MAX_NEAR], *best = NULL;
	Vector mins, maxs, at, nearest, best_at, best_point, dir;
	TraceResult check;
	float best_dist = reach;
	int i, j, n;

	if( reach <= 0.0f )
		return NULL;

	for( i = 0; i < 3; i++ )
	{
		mins[i] = Q_min( Q_min( from[i], head[i] ), grip[i] ) - reach;
		maxs[i] = Q_max( Q_max( from[i], head[i] ), grip[i] ) + reach;
	}
	n = UTIL_EntitiesInBox( list, VR_MELEE_MAX_NEAR, mins, maxs, FL_MONSTER );

	for( i = 0; i < n; i++ )
	{
		CBaseEntity *e = list[i];

		if( e == player || !e->IsAlive() || e->pev->takedamage == DAMAGE_NO || e->IsBSPModel() )
			continue;

		for( j = 0; j <= VR_MELEE_SAMPLES * 2 + 1; j++ )
		{
			float t = (float)( j % ( VR_MELEE_SAMPLES + 1 )) / VR_MELEE_SAMPLES, d;

			at = j <= VR_MELEE_SAMPLES ? from + ( head - from ) * t : grip + ( head - grip ) * t;
			d = VR_MeleeBoxPoint( at, e, nearest );
			if( d >= best_dist )
				continue;

			// the grip has to see it (the same monster in the way is fine)
			UTIL_TraceLine( grip, nearest, dont_ignore_monsters, ENT( player->pev ), &check );
			if( check.flFraction < 1.0f && check.pHit != e->edict() && ( check.vecEndPos - nearest ).Length() > VR_MELEE_SEE_SLACK )
				continue;

			best = e;
			best_dist = d;
			best_at = at;
			best_point = nearest;
		}
	}

	if( !best )
		return NULL;

	// a line from where the crowbar came nearest, into the monster
	dir = best_point - best_at;
	if( dir.Length() < 0.01f )
		dir = best->Center() - best_at;
	if( dir.Length() < 0.01f )
		dir = head - grip;
	dir = dir.Normalize();
	UTIL_TraceLine( best_at - dir * 2.0f, best_point + dir * 8.0f, dont_ignore_monsters, ENT( player->pev ), tr );
	if( tr->pHit != best->edict() || tr->fStartSolid || tr->fAllSolid )
	{
		memset( tr, 0, sizeof( *tr ));
		tr->flFraction = 0.5f;
		tr->vecEndPos = best_point;
		tr->vecPlaneNormal = -dir;
		tr->pHit = best->edict();
		tr->iHitgroup = HITGROUP_GENERIC;
	}
	return best;
}

void CCrowbar::VR_Melee( void )
{
	static cvar_t *flags_cvar, *haptic, *speed_cvar, *min_speed, *reach_cvar, *point[3];
	TraceResult tr, check;
	Vector ofs, prev, head, from, grip, start, end, dir;
	edict_t *ignore;
	CBaseEntity *pEntity;
	float dt, speed, scale, flVol = 1.0f;
	BOOL fHitWorld = TRUE;
	const char *how;

	if( !flags_cvar )
	{
		flags_cvar = CVAR_GET_POINTER( "vr_touch_flags" );
		haptic = CVAR_GET_POINTER( "vr_touch_haptic" );
		speed_cvar = CVAR_GET_POINTER( "vr_melee_v" );
		min_speed = CVAR_GET_POINTER( "vr_melee_speed" );
		reach_cvar = CVAR_GET_POINTER( "vr_melee_reach" );
		point[0] = CVAR_GET_POINTER( "vr_melee_x" );
		point[1] = CVAR_GET_POINTER( "vr_melee_y" );
		point[2] = CVAR_GET_POINTER( "vr_melee_z" );
	}

	if( !flags_cvar || !speed_cvar || !point[0] || !point[1] || !point[2] || !m_pPlayer || !m_pPlayer->IsAlive()
		|| !( (int)flags_cvar->value & VR_MELEE_POINT ) || !VR_PhysicalMelee() )
	{
		g_vrmelee.prev_valid = FALSE;
		return;
	}

	// server time starts over on every level (changelevel, load): forget the
	// last level's swing and hit, or every frame looks paused and the hit
	// delay waits for the old level's time
	if( gpGlobals->time < g_vrmelee.prev_time || gpGlobals->time < g_vrmelee.last_hit_time )
	{
		g_vrmelee.prev_valid = FALSE;
		g_vrmelee.prev_time = 0.0f;
		g_vrmelee.last_hit = NULL;
		g_vrmelee.last_hit_time = -VR_MELEE_SAME_DELAY;
		g_vrmelee.swish_down = FALSE;
		g_vrmelee.swish_time = -VR_MELEE_SWISH_DELAY;
		g_vrmelee.wall_armed = FALSE;
	}

	dt = gpGlobals->time - g_vrmelee.prev_time;
	if( g_vrmelee.prev_valid && dt <= 0.0f )
		return; // no time has passed (paused)

	ofs = Vector( point[0]->value, point[1]->value, point[2]->value );
	prev = g_vrmelee.prev;
	g_vrmelee.prev = ofs;
	g_vrmelee.prev_time = gpGlobals->time;
	if( !g_vrmelee.prev_valid || dt > VR_MELEE_MAX_STEP )
	{
		g_vrmelee.prev_valid = TRUE;
		return;
	}

	speed = speed_cvar->value;
	ignore = ENT( m_pPlayer->pev );
	head = m_pPlayer->pev->origin + ofs;
	from = m_pPlayer->pev->origin + prev;
	grip = m_pPlayer->GetGunPosition();

	// wall hits re-arm once the head is clear of every wall (not just
	// swinging slower: scraping along a wall stays fast)
	dir = head - grip;
	if( dir.Length() > 0.01f )
	{
		UTIL_TraceLine( grip, head + dir.Normalize() * VR_MELEE_REARM_GAP, ignore_monsters, ignore, &check );
		if( !check.fStartSolid && !check.fAllSolid && check.flFraction >= 1.0f )
			g_vrmelee.wall_armed = TRUE;
	}

	// the swing swishes through the air (the original miss sound, pitched up by speed);
	// a hit's sound on CHAN_ITEM plays over it
	if( speed < VR_MELEE_SWISH_REARM )
		g_vrmelee.swish_down = FALSE;
	else if( speed >= VR_MELEE_SWISH_SPEED && !g_vrmelee.swish_down && gpGlobals->time >= g_vrmelee.swish_time + VR_MELEE_SWISH_DELAY )
	{
		g_vrmelee.swish_down = TRUE;
		g_vrmelee.swish_time = gpGlobals->time;
		EMIT_SOUND_DYN( ENT( m_pPlayer->pev ), CHAN_WEAPON, "weapons/cbar_miss1.wav", Q_min( 1.0f, 0.4f + speed / 40.0f ),
			ATTN_NORM, 0, 94 + (int)Q_min( 12.0f, speed - VR_MELEE_SWISH_SPEED ) + RANDOM_LONG( 0, 6 ));
	}

	if( speed < ( min_speed ? min_speed->value : 2.0f ))
		return;

	// a monster within reach, first: it wins over the floor or wall the head also met
	how = "reach";
	start = grip;
	pEntity = VR_MeleeMonster( m_pPlayer, from, head, grip, reach_cvar ? reach_cvar->value : VR_MELEE_REACH, &tr );
	if( pEntity )
	{
		end = tr.vecEndPos;
		goto hit;
	}

	// the head's path since the last frame, if the grip can reach what it hit
	how = "swing";
	start = from;
	end = head;
	UTIL_TraceLine( start, end, dont_ignore_monsters, ignore, &tr );
	if( tr.fStartSolid || tr.fAllSolid )
	{
		tr.flFraction = 1.0f;
	}
	else if( tr.flFraction < 1.0f )
	{
		CBaseEntity *pHit = CBaseEntity::Instance( tr.pHit );

		// something else in between blocks it; on the same monster the grip's
		// line may well meet it elsewhere first (its front), but the same
		// brush (a wall) has to be met at the hit point itself, or the swing
		// came round through the wall
		UTIL_TraceLine( grip, tr.vecEndPos, dont_ignore_monsters, ignore, &check );
		if( check.flFraction < 1.0f && ( check.pHit != tr.pHit
			|| (( !pHit || pHit->IsBSPModel() ) && ( check.vecEndPos - tr.vecEndPos ).Length() > VR_MELEE_SEE_SLACK )))
			tr.flFraction = 1.0f;
	}

	// or the shaft
	if( tr.flFraction >= 1.0f )
	{
		how = "shaft";
		start = grip;
		end = head;
		UTIL_TraceLine( start, end, dont_ignore_monsters, ignore, &tr );
		if( tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 1.0f )
			return;
	}

	pEntity = CBaseEntity::Instance( tr.pHit );
	if( !pEntity )
		return;

	// a wall takes a real blow into its surface, once per time out of the walls
	if( pEntity->IsBSPModel() )
	{
		dir = head - from;
		if( !g_vrmelee.wall_armed || dir.Length() < 0.01f
			|| -DotProduct( dir.Normalize(), tr.vecPlaneNormal ) * speed < VR_MELEE_WALL_SPEED )
			return;
	}

hit:
	if( gpGlobals->time < g_vrmelee.last_hit_time + ( (CBaseEntity *)g_vrmelee.last_hit == pEntity ? VR_MELEE_SAME_DELAY : VR_MELEE_OTHER_DELAY ))
		return;
	g_vrmelee.last_hit = pEntity;
	g_vrmelee.last_hit_time = gpGlobals->time;
	if( pEntity->IsBSPModel() )
		g_vrmelee.wall_armed = FALSE;

	dir = head - from;
	if( dir.Length() < 0.01f )
		dir = end - start;
	dir = dir.Normalize();
	scale = Q_min( VR_MELEE_MAX_SCALE, Q_max( VR_MELEE_MIN_SCALE, speed / VR_MELEE_FULL_SPEED ));

	ALERT( at_aiconsole, "VR: crowbar hit %s at %.1f m/s (%s), %.1f damage\n", STRING( pEntity->pev->classname ), speed,
		how, gSkillData.plrDmgCrowbar * scale );

	if( haptic )
		haptic->value = (float)( (int)haptic->value | VR_MELEE_KNOCK );
	m_pPlayer->SetAnimation( PLAYER_ATTACK1 );

	ClearMultiDamage();
	pEntity->TraceAttack( m_pPlayer->pev, gSkillData.plrDmgCrowbar * scale, dir, &tr, DMG_CLUB );
	ApplyMultiDamage( m_pPlayer->pev, m_pPlayer->pev );

	if( pEntity->Classify() != CLASS_NONE && pEntity->Classify() != CLASS_MACHINE )
	{
		// thwack or smack
		switch( RANDOM_LONG( 0, 2 ) )
		{
		case 0:
			EMIT_SOUND( ENT( m_pPlayer->pev ), CHAN_ITEM, "weapons/cbar_hitbod1.wav", 1.0f, ATTN_NORM );
			break;
		case 1:
			EMIT_SOUND( ENT( m_pPlayer->pev ), CHAN_ITEM, "weapons/cbar_hitbod2.wav", 1.0f, ATTN_NORM );
			break;
		case 2:
			EMIT_SOUND( ENT( m_pPlayer->pev ), CHAN_ITEM, "weapons/cbar_hitbod3.wav", 1.0f, ATTN_NORM );
			break;
		}
		m_pPlayer->m_iWeaponVolume = CROWBAR_BODYHIT_VOLUME;
		if( !pEntity->IsAlive() )
			return;
		flVol = 0.1f;
		fHitWorld = FALSE;
	}

	if( fHitWorld )
	{
		// the surface's own sound, the strike and the dent
		float fvolbar = TEXTURETYPE_PlaySound( &tr, start, start + ( end - start ) * 2.0f, BULLET_PLAYER_CROWBAR );

		EMIT_SOUND_DYN( ENT( m_pPlayer->pev ), CHAN_ITEM, RANDOM_LONG( 0, 1 ) ? "weapons/cbar_hit2.wav" : "weapons/cbar_hit1.wav",
			fvolbar, ATTN_NORM, 0, 98 + RANDOM_LONG( 0, 3 ));
		DecalGunshot( &tr, BULLET_PLAYER_CROWBAR );
	}

	m_pPlayer->m_iWeaponVolume = (int)( flVol * CROWBAR_WALLHIT_VOLUME );
}
#endif

#if CROWBAR_IDLE_ANIM
void CCrowbar::WeaponIdle( void )
{
	if( m_flTimeWeaponIdle < UTIL_WeaponTimeBase() )
	{
		int iAnim;
		float flRand = UTIL_SharedRandomFloat( m_pPlayer->random_seed, 0, 1 );
		if( flRand > 0.9f )
		{
			iAnim = CROWBAR_IDLE2;
			m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + 160.0f / 30.0f;
		}
		else
		{
			if( flRand > 0.5f )
			{
				iAnim = CROWBAR_IDLE;
				m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + 70.0f / 25.0f;
			}
			else
			{
				iAnim = CROWBAR_IDLE3;
				m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + 160.0f / 30.0f;
			}
		}
		SendWeaponAnim( iAnim );
	}
}
#endif
