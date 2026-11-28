////////////////////////////////////////////////////////////////////////////
//
//  CAIUnit.hpp :  CAIUnit object declaration
//                 Divide and Conquer AI
//               
//  Last update:    06/09/96
//
//  Copyright (c) 1995, 1996. Windward Studios, Inc. - All Rights Reserved
//
////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "terrain.inl"
#include "netapi.h"
#include "player.h"

#include "caicopy.hpp"

#include <unordered_map>  // CAIUnitList O(1) id index

#ifndef __CAIUNIT_HPP__
#define __CAIUNIT_HPP__

//
// this class will contain an AI specific data for 
// instances of D&C vehicles and buildings
//
class CAIUnit : public CObject
{
protected:
	CHexCoord	m_hexLastDest;		// last place/time for SetDest (so don't repeat)
	DWORD			m_timeLastDest;
	DWORD			m_dwTimeLastAtkCmd;	// last time AttackUnit() was issued (attack-alert
										// feedback-loop cooldown; transient, not saved)
	DWORD			m_dwStuckSince;		// stuck-watch timer (transient; CAI_ROUTE_X is router-owned)
	DWORD			m_dwStuckHex;		// stuck-watch last hex, MAKELPARAM packed (transient)
	DWORD			m_dwResendDest;		// 5-min rescue: last resent dest, MAKELPARAM (transient)
	WORD			m_wResendCnt;		// consecutive resends to that dest (oscillating-crane escape)
	DWORD			m_dwInBldgSince;	// census: first sweep this truck was seen inside a bldg (transient)
	DWORD			m_dwErrHex;			// error-restage: last error position, MAKELPARAM (transient)
	WORD			m_wErrCnt;			// consecutive error-restages from that hex (traffic-knot escape)
	DWORD			m_dwRoadStopSeen;	// dead-run guard: first stopped observation (transient)
	DWORD			m_dwClaimHex;		// #69 router claim liveness: last observed head hex, MAKELPARAM (transient)
	DWORD			m_dwClaimStill;		// #69 router claim liveness: start of the current standstill (transient)

	DWORD m_dwID;
	int m_iOwner;
	int m_iType;		// value of CUnit::building
						// or CUnit::vehicle
	int m_iTypeUnit;	// CStructureData or CTransportData id

	BOOL m_bControl;	// indicates if unit is controled
						// by the AI, FALSE=HP unit
	WORD m_wGoal;		// current goal of this unit
	WORD m_wTask;		// current task of this unit
	DWORD m_dwData;		// possible id of building/opfor attacking

	WORD m_wStatus;		// a status flag to use generally

	WORD *m_pwaParams;	// an array of commodities needed
						// if this unit is a building
						// or carried if unit is a vehicle

	DWORD *m_pdwaParams;	// a DWORD version of array

	CAICopyList *m_plCopyData;  // list of CAICopy objects that
								// provide CVehicle/CBuilding support
//
// maintain a flag to indicate what the data is in each
// copy data data object
//
// store the appropriate data to reflect:
//
// CUnitData
// CBuildMaterials
// CBuildMine
// CBuildFarm
// CBuildVehicle
// CStructureData
// CTransportData
// CBuilding
// CVehicle
//



public:
	CAIUnit( DWORD dwID, int iOwner, int iType, int iTypeUnit );
	~CAIUnit();
	// master's fuller member-init list + our transient AI-state members
	CAIUnit( )
	    : m_bControl( ), m_dwData( ), m_dwID( ), m_iOwner( ), m_iType( ), m_iTypeUnit( ), m_pdwaParams( ),
	      m_pwaParams( ), m_plCopyData( ), m_timeLastDest( ), m_wGoal( ), m_wStatus( ), m_wTask( ),
	      m_dwTimeLastAtkCmd( 0 ), m_dwStuckSince( 0 ), m_dwStuckHex( 0 ), m_dwResendDest( 0 ), m_wResendCnt( 0 ),
	      m_dwInBldgSince( 0 ), m_dwErrHex( 0 ), m_wErrCnt( 0 ), m_dwRoadStopSeen( 0 ), m_dwClaimHex( 0 ),
	      m_dwClaimStill( 0 ) {};

	// attack-alert feedback-loop cooldown (see CAITaskMgr::AttackAlert)
	DWORD GetTimeLastAtkCmd( void ) const { return m_dwTimeLastAtkCmd; }
	// stuck-watch accessors (CAIMgr::HandleStuckVehicles)
	DWORD GetStuckSince( void ) const { return m_dwStuckSince; }
	void  SetStuckSince( DWORD dw ) { m_dwStuckSince = dw; }
	DWORD GetStuckHex( void ) const { return m_dwStuckHex; }
	void  SetStuckHex( DWORD dw ) { m_dwStuckHex = dw; }
	// consecutive 5-min resends to the same dest; returns the updated count
	int  NoteResend( DWORD dwDest )
	{
		if ( dwDest == m_dwResendDest ) ++m_wResendCnt;
		else { m_dwResendDest = dwDest; m_wResendCnt = 1; }
		return m_wResendCnt;
	}
	void ClearResend( void ) { m_dwResendDest = 0; m_wResendCnt = 0; }
	// consecutive blocked-error restages from the same hex; returns the updated count
	int NoteErrRestage( DWORD dwHex )
	{
		if ( dwHex == m_dwErrHex ) ++m_wErrCnt;
		else { m_dwErrHex = dwHex; m_wErrCnt = 1; }
		return m_wErrCnt;
	}
	DWORD GetInBldgSince( void ) const { return m_dwInBldgSince; }
	void  SetInBldgSince( DWORD dw ) { m_dwInBldgSince = dw; }
	// dead-run guard: TRUE once a stop has persisted 30s across passes
	BOOL NoteRoadStop( DWORD dwNow )
	{
		if ( m_dwRoadStopSeen == 0 ) { m_dwRoadStopSeen = dwNow; return FALSE; }
		if ( dwNow - m_dwRoadStopSeen < 30 * 1000 ) return FALSE;
		m_dwRoadStopSeen = 0; return TRUE;
	}
	void ClearRoadStop( void ) { m_dwRoadStopSeen = 0; }
	// #69 router claim liveness (CAIRouter::ClaimIsLive). How long, in ms, this
	// truck has stood on the SAME hex: 0 the moment it changes hex (and on the
	// first observation of a hex). What is stored is the START of the standstill,
	// not a count, so several observations in one router pass cannot inflate the
	// dwell and the answer does not depend on the sampling rate. Transient.
	DWORD NoteClaimStill( DWORD dwHex, DWORD dwNow )
	{
		if ( dwHex != m_dwClaimHex || m_dwClaimStill == 0 )
		{
			m_dwClaimHex   = dwHex;
			m_dwClaimStill = dwNow ? dwNow : 1;	// 0 is the "no standstill yet" sentinel
			return 0;
		}
		return dwNow - m_dwClaimStill;
	}
	// every (re)assignment earns a full fresh window - without this a truck that
	// just lost a claim for standing still would lose the next one on sight
	void ClearClaimProgress( void ) { m_dwClaimHex = 0; m_dwClaimStill = 0; }
	// bypass the 30s same-dest dedupe for ONE deliberate retry (clamped-path resume)
	void  ForceNextDest( void ) { m_timeLastDest = 0; }

	DWORD GetID( void );
	void SetID( DWORD );
	int GetOwner( void );
	void SetOwner( int );
	int GetType( void );
	void SetType( int iType );
	int GetTypeUnit( void );
	BOOL IsControl( void );
	void SetControl( BOOL );
	WORD GetTask( void );
	void SetTask( WORD wTask );
	WORD GetGoal( void );
	void SetGoal( WORD wGoal );
	DWORD GetDataDW( void );
	void SetDataDW( DWORD );
	WORD GetStatus( void );
	void SetStatus( WORD );

	WORD GetParam( WORD wOffset );
	void SetParam( WORD wOffset, WORD wValue );
	DWORD GetParamDW( WORD wOffset );
	void SetParamDW( WORD wOffset, DWORD dwValue );
	void ClearParamDW( void );
	void ClearParam( void );

	void Update( CUnitData const *pData );
	void Update( CBuildMaterials const *pData );
	void Update( CBuildMine const *pData );
	void Update( CBuildFarm const *pData );
	void Update( CBuildUnit const *pData );

	void Update( CStructureData const *pData );
	void Update( CTransportData const *pData );
	void Update( CBuilding *pData );
	void Update( CVehicle *pData );

	// Tier-B snapshot path (aisnap.h): fill the copy from the per-tick world
	// snapshot instead of the live (cs-locked) game objects. ServeFromSnapshot
	// returns FALSE when the snapshot can't serve the request (disabled, unit
	// not in snapshot, or no production record) -> caller uses the locked path.
	BOOL ServeFromSnapshot( int iType );
	void UpdateFromSnap( const struct AiBldgSnap &snap );
	void UpdateFromSnap( const struct AiVehSnap &snap );

	// critical section used (legacy path; snapshot path is lock-free)
	CAICopy *GetCopyData( int iType );
	void RepairVehicle( void );
	void RepairBuilding( void );
	void SetDestination( CAIUnit *pCAIBldg );
	void SetDestination( CSubHex& subHexDest );
	void SetDestination( CHexCoord& m_hex );
	void UnloadCargo( void );
	void LoadUnit( DWORD dwCargo );
	void AttackUnit( DWORD dwTarget );
	int AttackCount( void );
	BOOL IsAttacked( void );
	void AttackedBy( DWORD dwAttacker );
	void MoveMaterial( int iMaterial, int iQty, 
		DWORD dwFromID, DWORD dwToID );
};

#include "ai_opportunity_fire.h"

class CAIUnitList : public CObList
{
	// O(1) id -> unit index (2026-06-11). GetUnit/GetUnitNY were O(n) list
	// walks and dominated per-message AI cost in large games (~2300 units,
	// mfc.iterpos ~2M/s profiled). The index is kept exact by shadowing the
	// only CObList mutators used on unit lists (AddTail / RemoveAt /
	// RemoveHead / RemoveAll) -- every internal helper (AddUnit, RemoveUnit,
	// RemoveUnits, DeleteList, Load) routes through them, and every call site
	// uses a CAIUnitList-typed pointer, so non-virtual name hiding applies.
	// Each list is touched by a single thread (its AI's), so no locking.
	std::unordered_map<DWORD, class CAIUnit*> m_index;
    std::shared_ptr<const AiOpportunityFire::KnownUnits> m_knownIds;

public:
	CAIUnitList() {};
	~CAIUnitList();

	// shadowed CObList mutators -- keep m_index exact (see comment above)
	POSITION AddTail( CObject *pObj );
	void RemoveAt( POSITION pos );
	CObject *RemoveHead( void );
	void RemoveAll( void );

	std::shared_ptr<const AiOpportunityFire::KnownUnits> SnapshotIds();
	CAIUnit *GetUnitNY( DWORD dwId );
	CAIUnit *GetUnit( DWORD dwID );
	void ClearTarget( DWORD dwTarget );
	CAIUnit *GetClosestRepair( int iPlayer, int iBldg, CHexCoord& hex );
	int GetRepairCount( int iPlayer, DWORD dwRepBldg );
	CAIUnit *GetClosest( int iPlayer, int iBldg, CHexCoord& hex );
	void AddUnit( DWORD dwID );
	void RemoveUnits( int iPlayer );
	void RemoveUnit( DWORD dwID, BOOL bObjectToo = TRUE );
	void DeleteList( void );

	// critical section used
	CAIUnit *GetOpForUnit( DWORD dwId );
    void     Load( CArchive& ar );
    void     Save( CArchive& ar );
};

#endif // __CAIUNIT_HPP__
