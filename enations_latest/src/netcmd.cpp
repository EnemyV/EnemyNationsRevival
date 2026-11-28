//---------------------------------------------------------------------------
//
//	Copyright (c) 1995, 1996. Windward Studios, Inc.
//	All Rights Reserved.
//
//---------------------------------------------------------------------------


// netapi.cpp : implementation file
//

#include "netcmd.h"

#include "edicts.h"
#include "ipcmsg.hpp"
#include "building.inl"
#include "lastplnt.h"
#include "player.h"
#include "stdafx.h"
#include "terrain.inl"
#include "unit.inl"
#include "vehicle.inl"


#ifdef _DEBUG
#undef THIS_FILE
static char BASED_CODE THIS_FILE[] = __FILE__;
#endif
#define new DEBUG_NEW


/////////////////////////////////////////////////////////////////////////////
// set up messages

CNetReady::CNetReady( CInitData* pId ): CNetCmd( cmd_ready )
{

    m_iPlyrNum = theGame.GetMe( )->GetNetNum( );
    m_InitData = *pId;

    ASSERT_CMD( this );
}

CNetYouAre::CNetYouAre( int iPlyr ): CNetCmd( cmd_you_are )
{

    m_iPlyrNum = iPlyr;
    if ( theGame.GetServer( ) == NULL )
        m_iServerNum = 0;
    else
        m_iServerNum = theGame.GetServer( )->GetPlyrNum( );
    ASSERT_CMD( this );
}

// pData is a received record. FitsBuffer has already checked m_iLen and the name against
// the datagram, but the copy is still sized and filled so it cannot overrun: a peer's
// m_iLen of 12 was a heap overflow here, and a negative one an uncaught bad_alloc.
CNetPlyrJoin* CNetPlyrJoin::Alloc( const CNetPlyrJoin* pData )
{

    int iLen = pData->m_iLen;
    if ( iLen < (int)sizeof( CNetPlyrJoin ) )
        iLen = sizeof( CNetPlyrJoin );
    if ( iLen > (int)VP_MAXSENDDATA )
        iLen = VP_MAXSENDDATA;
    CNetPlyrJoin* pRtn = (CNetPlyrJoin*)new char[iLen];

    pRtn->m_bMsg = CNetCmd::cmd_plyr_join;

    pRtn->m_iLen     = iLen;
    pRtn->m_iPlyrNum = pData->m_iPlyrNum;
    pRtn->m_iPwrHave = pData->m_iPwrHave;
    pRtn->m_iPwrNeed = pData->m_iPwrNeed;
    pRtn->m_iPplHave = pData->m_iPplHave;
    pRtn->m_iPplNeed = pData->m_iPplNeed;
    for ( int iOn = 0; iOn < CMaterialTypes::num_types; iOn++ ) pRtn->m_iMat[iOn] = pData->m_iMat[iOn];
    pRtn->m_iRsrchLevel = pData->m_iRsrchLevel;
    pRtn->m_iNumBldgs   = pData->m_iNumBldgs;
    pRtn->m_iNumVeh     = pData->m_iNumVeh;
    pRtn->m_bAvail      = pData->m_bAvail;

    const int cbName = iLen - (int)( pRtn->m_sName - (char*)pRtn );
    int       iCh    = 0;
    for ( ; ( iCh < cbName - 1 ) && ( pData->m_sName[iCh] != 0 ); iCh++ ) pRtn->m_sName[iCh] = pData->m_sName[iCh];
    pRtn->m_sName[iCh] = 0;

    return ( pRtn );
}

CNetPlyrJoin* CNetPlyrJoin::Alloc( const CPlayer* pPlyr )
{

    int           iLen = sizeof( CNetPlyrJoin ) + strlen( pPlyr->GetName( ) ) + 2;
    CNetPlyrJoin* pRtn = (CNetPlyrJoin*)new char[iLen];

    pRtn->m_bMsg = CNetCmd::cmd_plyr_join;

    pRtn->m_iLen     = iLen;
    pRtn->m_iPlyrNum = pPlyr->GetPlyrNum( );
    pRtn->m_iPwrHave = pPlyr->GetPwrHave( );
    pRtn->m_iPwrNeed = pPlyr->GetPwrNeed( );
    pRtn->m_iPplHave = pPlyr->GetPplBldg( );
    pRtn->m_iPplNeed = pPlyr->GetPplNeedBldg( );

    for ( int iOn = 0; iOn < CMaterialTypes::num_types; iOn++ ) pRtn->m_iMat[iOn] = pPlyr->GetMaterialHave( iOn );
    pRtn->m_iMat[CMaterialTypes::food] = pPlyr->GetFood( );
    pRtn->m_iMat[CMaterialTypes::gas]  = pPlyr->GetGasHave( );

    pRtn->m_iRsrchLevel = 0;
    for ( int iOn = 0; iOn < CRsrchArray::num_types; iOn++ )
        if ( ( ( (CPlayer*)pPlyr )->GetRsrch( iOn ).m_bDiscovered ) && ( theRsrch[iOn].m_iPtsRequired > 0 ) )
            pRtn->m_iRsrchLevel++;

    pRtn->m_iNumBldgs = pPlyr->GetBldgsHave( );
    pRtn->m_iNumVeh   = pPlyr->GetVehsHave( );
    strcpy( pRtn->m_sName, pPlyr->GetName( ) );

    if ( theApp.m_pCreateGame != NULL )
        pRtn->m_bAvail = pPlyr->GetState( ) != CPlayer::ready;
    else
        pRtn->m_bAvail = pPlyr->IsAI( );

    return ( pRtn );
}

CNetPlayer* CNetCmd::AllocPlayer( CPlayer* pPlr )
{

    ASSERT_VALID( pPlr );

    int         iLen = sizeof( CNetPlayer ) + strlen( pPlr->GetName( ) ) + 1;
    CNetPlayer* pMsg = (CNetPlayer*)new char[iLen];
    pMsg->m_iLen     = iLen;
    pMsg->m_bMsg     = CNetCmd::cmd_player;
    pMsg->m_iPlyrNum = pPlr->GetPlyrNum( );
    pMsg->m_iNetNum  = pPlr->GetNetNum( );
    pMsg->m_InitData = pPlr->m_InitData;
    pMsg->m_bAI      = pPlr->IsAI( );
    pMsg->m_bLocal   = FALSE;
    pMsg->m_bServer  = FALSE;
    strcpy( pMsg->m_sName, pPlr->GetName( ) );

    ASSERT_CMD( pMsg );
    return ( pMsg );
}

CNetChat* CNetChat::Alloc( const CPlayer* pPlyr, const char* psMsg )
{

    int       iLen = strlen( psMsg ) + 1;
    CNetChat* pRtn = (CNetChat*)new char[sizeof( CNetChat ) + iLen + 1];
    pRtn->m_iLen   = sizeof( CNetChat ) + iLen;

    pRtn->m_bMsg = CNetCmd::cmd_chat;
    if ( pPlyr != NULL )
        pRtn->m_iPlyrNetNum = pPlyr->GetNetNum( );
    else
        pRtn->m_iPlyrNetNum = theGame.GetMyNetNum( );
    memcpy( pRtn->m_sMsg, psMsg, iLen );

    return ( pRtn );
}

CNetStart::CNetStart( unsigned uRand, int iSide, int iSideSize, int iAiDiff, int iNumAi, int iNumHp, int iStart,
                      int iWorldType, int iRivers, int iOcean )
    : CNetCmd( cmd_start )
{

    m_uRand      = uRand;
    m_iSide      = iSide;
    m_iSideSize  = iSideSize;
    m_iAi        = iAiDiff;
    m_iNumAi     = iNumAi;
    m_iNumHp     = iNumHp;
    m_iStart     = iStart;
    m_iWorldType = iWorldType;
    m_iRivers    = iRivers;
    m_iOcean     = iOcean;
    ASSERT_CMD( this );
}

CNetInitDone::CNetInitDone( CPlayer const* pPlyr ): CNetCmd( cmd_init_done )
{

    m_iPlyrNum = pPlyr->GetNetNum( );
}

CNetToAi::CNetToAi( int netId ): CNetCmd( cmd_to_ai )
{
    m_iPlyrNum = netId;
}

CNetGetFile::CNetGetFile( CPlayer* pPlyr, CPlayer* pPlyrSrvr, int iBufLen ): CNetCmd( cmd_get_file )
{

    m_iPlyrNum      = pPlyr->GetPlyrNum( );
    m_iServerNum    = pPlyrSrvr->GetPlyrNum( );
    m_iServerNetNum = pPlyrSrvr->GetNetNum( );
    m_iBufLen       = iBufLen;
}


/////////////////////////////////////////////////////////////////////////////
// game messages

void _CMsgBldg::ctor( )
{

    m_iPlyrNum = 0;
    m_dwIDBldg = 0;
    m_dwIDVeh  = 0;
    m_iDir     = 0;
    m_iType    = 0;
    m_iWhy     = 0;
    m_bShow    = FALSE;
}

void _CMsgVeh::ctor( )
{

    m_dwIDBldg   = 0;
    m_dwID       = 0;
    m_iPlyrNum   = 0;
    m_iType      = 0;
    m_iRouteMode = 0;
    m_iDelay     = 0;
}

const _CMsgVehGo _CMsgVehGo::operator=( _CMsgVehGo const& src )
{

    m_dwID       = src.m_dwID;
    m_iPlyrNum   = src.m_iPlyrNum;
    m_ptDest     = src.m_ptDest;
    m_ptNext     = src.m_ptNext;
    m_ptHead     = src.m_ptHead;
    m_ptTail     = src.m_ptTail;
    m_hexNext    = src.m_hexNext;
    m_hexDest    = src.m_hexDest;
    m_iDir       = src.m_iDir;
    m_iTurretDir = src.m_iTurretDir;
    m_iXadd      = src.m_iXadd;
    m_iYadd      = src.m_iYadd;
    m_iDadd      = src.m_iDadd;
    m_iTadd      = src.m_iTadd;
    m_iMode      = src.m_iMode;
    m_iOwn       = src.m_iOwn;
    m_iStepsLeft = src.m_iStepsLeft;
    m_iSpeed     = src.m_iSpeed;
    m_dwBlocker  = src.m_dwBlocker;
    m_bOnWater   = src.m_bOnWater;

    return ( *this );
}

CMsgPlaceBldg::CMsgPlaceBldg( CHexCoord const& hex, int iDir, int iBldg ): _CMsgBldg( place_bldg )
{

    m_dwIDBldg = m_dwIDVeh = 0;
    m_hexBldg              = hex;
    m_iDir                 = iDir;
    m_iType                = iBldg;
    m_bShow                = FALSE;
    ASSERT_CMD( this );
}

CMsgPlaceVeh::CMsgPlaceVeh( CBuilding* pBldg, CHexCoord const& hexDest, int iPlyr, int iType ): _CMsgVeh( place_veh )
{

    m_dwID     = 0;
    m_dwIDBldg = pBldg->GetID( );
    if ( iPlyr == -1 )
        m_iPlyrNum = pBldg->GetOwner( )->GetPlyrNum( );
    else
        m_iPlyrNum = iPlyr;
    m_iType      = iType;
    m_hexDest    = hexDest;
    m_iRouteMode = CVehicle::cant_deploy;

    CSubHex _next;
    CVehicle::GetExitLoc( pBldg, iType, _next, m_ptHead, m_ptTail );

    ASSERT_CMD( this );
}

CMsgPlaceVeh::CMsgPlaceVeh( CHexCoord const& hex, CHexCoord const& hexDest, int iPlyr, int iType )
    : _CMsgVeh( place_veh )
{

    m_dwID     = 0;
    m_dwIDBldg = 0;
    if ( iPlyr == -1 )
        m_iPlyrNum = theGame.GetMe( )->GetPlyrNum( );
    else
        m_iPlyrNum = iPlyr;
    m_iType    = iType;
    m_ptHead.x = m_ptTail.x = hex.X( ) * 2;
    m_ptHead.y              = hex.Y( ) * 2;
    m_ptTail.y              = hex.Y( ) * 2 + 1;
    m_ptTail.Wrap( );
    m_hexDest    = hexDest;
    m_iRouteMode = CVehicle::stop;
    ASSERT_CMD( this );
}

CMsgVehNew::CMsgVehNew( CVehicle const* pVeh, DWORD dwIDBldg ): _CMsgVeh( veh_new )
{

    m_dwIDBldg   = dwIDBldg;
    m_dwID       = pVeh->GetID( );
    m_iPlyrNum   = pVeh->GetOwner( )->GetPlyrNum( );
    m_iType      = pVeh->GetData( )->GetType( );
    m_ptHead     = pVeh->GetPtHead( );
    m_ptTail     = pVeh->GetPtTail( );
    m_hexDest    = pVeh->GetHexDest( );
    m_iRouteMode = pVeh->GetRouteMode( );

    ASSERT_CMD( this );
}

CMsgBuildBldg::CMsgBuildBldg( CVehicle const* pVeh, CHexCoord const& hex, int iDir, int iBldg ): _CMsgBldg( build_bldg )
{

    ASSERT_VALID_OR_NULL( pVeh );

    m_dwIDBldg = 0;
    if ( pVeh == NULL )
    {
        TRAP( );
        m_iPlyrNum = 0;
        m_dwIDVeh  = 0;
        m_bShow    = FALSE;
    }
    else
    {
        m_iPlyrNum = pVeh->GetOwner( )->GetPlyrNum( );
        m_dwIDVeh  = pVeh->GetID( );
        if ( pVeh->GetOwner( )->IsMe( ) )
            m_bShow = theApp.IsShareware( );
        else
            m_bShow = FALSE;
    }

    m_hexBldg = hex;
    m_iDir    = iDir;
    m_iType   = iBldg;
    ASSERT_CMD( this );
}

CMsgBuildVeh::CMsgBuildVeh( CBuilding const* pBldg, int iVehType, int iNum ): CNetCmd( build_veh )
{

    ASSERT_VALID( pBldg );

    m_dwID     = pBldg->GetID( );
    m_iVehType = iVehType;
    m_iNum     = iNum;
    ASSERT_CMD( this );
}

CMsgBuildRoad::CMsgBuildRoad( CVehicle const* pVeh ): _CMsgRoad( build_road )
{

    ASSERT_VALID( pVeh );

    m_iPlyrNum = pVeh->GetOwner( )->GetPlyrNum( );
    m_dwID     = pVeh->GetID( );
    m_hexBuild = pVeh->GetHexHead( );
    m_iMode    = street;

    ASSERT_CMD( this );
}

CMsgBuildBridge::CMsgBuildBridge( CVehicle const* pVeh, CHexCoord const& hexEnd ): _CMsgBridge( build_bridge )
{

    ASSERT_VALID( pVeh );

    m_iPlyrNum = pVeh->GetOwner( )->GetPlyrNum( );
    m_dwIDVeh  = pVeh->GetID( );
    m_dwIDBrdg = 0;
    m_hexStart = pVeh->GetHexHead( );
    m_hexEnd   = hexEnd;
    m_iMode    = street;

    ASSERT_CMD( this );
}

CMsgVehGoto::CMsgVehGoto( CVehicle const* pVeh ): _CMsgVehGo( veh_goto )
{

    ASSERT_VALID_LOC( pVeh );

    m_dwID     = pVeh->GetID( );
    m_iPlyrNum = pVeh->GetOwner( )->GetPlyrNum( );
    m_ptDest   = pVeh->m_ptDest;
    m_ptNext   = pVeh->m_ptNext;
    m_ptHead   = pVeh->m_ptHead;
    m_ptTail   = pVeh->m_ptTail;
    m_hexNext  = pVeh->m_hexNext;
    m_hexDest  = pVeh->m_hexDest;
    m_iDir     = pVeh->m_iDir;

    if ( pVeh->GetTurret( ) )
        m_iTurretDir = pVeh->GetTurret( )->GetDir( );

    m_iXadd      = pVeh->m_iXadd;
    m_iYadd      = pVeh->m_iYadd;
    m_iDadd      = pVeh->m_iDadd;
    m_iTadd      = pVeh->m_iTadd;
    m_iMode      = pVeh->GetRouteMode( );
    m_iOwn       = pVeh->GetHexOwnership( );
    m_iStepsLeft = pVeh->m_iStepsLeft;
    m_iSpeed     = pVeh->m_iSpeed;

    m_bOnWater = pVeh->IsOnWater( );

    ASSERT_CMD( this );
}

void CMsgVehGoto::ToErr( CUnit const* pBlk )
{

    ASSERT( m_ptDest != m_ptHead );

    m_bMsg = err_veh_goto;

    if ( pBlk == NULL )
        m_dwBlocker = NULL;
    else
        m_dwBlocker = pBlk->GetID( );
}

CMsgTransMat::CMsgTransMat( CUnit const* pSrc, CUnit const* pDest ): CNetCmd( trans_mat )
{

    TRAP( );
    m_dwIDSrc  = pSrc->GetID( );
    m_dwIDDest = pDest->GetID( );
    memset( m_aiMat, 0, sizeof( m_aiMat ) );
}

CMsgUnitControl::CMsgUnitControl( CUnit const* pUnit, int iCmd ): CNetCmd( unit_control )
{

    ASSERT_VALID( pUnit );
    TRAP( );

    m_dwID = pUnit->GetID( );
    m_cCmd = iCmd;
    ASSERT_CMD( this );
}

CMsgUnitDamage::CMsgUnitDamage( CUnit const* pTarget, CUnit const* pShoot, CUnit const* pDamage, int iDamage )
    : CNetCmd( unit_damage )
{

    ASSERT_VALID_OR_NULL( pTarget );
    ASSERT_VALID( pShoot );
    ASSERT_VALID_OR_NULL( pDamage );

    if ( pTarget != NULL )
    {
        m_dwIDTarget  = pTarget->GetID( );
        m_iPlyrTarget = pTarget->GetOwner( )->GetPlyrNum( );
    }
    else
    {
        m_dwIDTarget  = 0;
        m_iPlyrTarget = -1;
    }

    m_dwIDShoot  = pShoot->GetID( );
    m_iPlyrShoot = pShoot->GetOwner( )->GetPlyrNum( );

    if ( pDamage != NULL )
    {
        m_dwIDDamage  = pDamage->GetID( );
        m_iPlyrDamage = pDamage->GetOwner( )->GetPlyrNum( );
    }
    else
    {
        m_dwIDDamage  = 0;
        m_iPlyrDamage = -1;
    }

    m_iDamageShot = iDamage;
}

CMsgUnitDamage::CMsgUnitDamage( CMsgCompUnitDamageElem* pElem )
    : CNetCmd( unit_damage )  // was default-constructed: the TYPE was never
                              // set, so the AI repack switch matched nothing -
                              // every batched damage message reached the AI as
                              // a blank (dead letter; bridge-reject pattern)
{

    CUnit* pShoot  = ::GetUnit( pElem->m_dwKiller );
    CUnit* pDamage = ::GetUnit( pElem->m_dwID );

    if ( pShoot != NULL )
    {
        m_dwIDShoot  = pShoot->GetID( );
        m_iPlyrShoot = pShoot->GetOwner( )->GetPlyrNum( );
    }
    else
    {
        m_dwIDShoot  = 0;
        m_iPlyrShoot = -1;
    }

    if ( pDamage != NULL )
    {
        m_dwIDDamage  = pDamage->GetID( );
        m_iPlyrDamage = pDamage->GetOwner( )->GetPlyrNum( );
    }
    else
    {
        m_dwIDDamage  = 0;
        m_iPlyrDamage = -1;
    }

    // the element carries no separate target: the damaged unit IS the target.
    // -1 here made every AI classifier (m_idata3 == m_iPlayer) reject the
    // message - batched war damage NEVER reached ConsiderThreats/DamageAlert
    // (no attitude grind, no retaliation; unit_attacked carried combat alone)
    m_dwIDTarget  = m_dwIDDamage;
    m_iPlyrTarget = m_iPlyrDamage;
    m_iDamageShot = pElem->m_wDamage;
}

CMsgUnitSetDamage::CMsgUnitSetDamage( CMsgCompUnitDamageElem* pElem )
    : CNetCmd( unit_set_damage )  // same missing-type dead letter as above
{

    m_dwIDDamage   = pElem->m_dwID;
    m_dwIDShoot    = pElem->m_dwKiller;
    m_iDamageLevel = pElem->m_wDamage;
}

CMsgUnitRepair::CMsgUnitRepair( CUnit const* pUnit, int iRepair ): CNetCmd( unit_repair )
{

    m_dwID         = pUnit->GetID( );
    m_iPlyr        = pUnit->GetOwner( )->GetPlyrNum( );
    m_iRepair      = iRepair;
    m_iDamageLevel = pUnit->GetDamagePoints( ) + iRepair;
}

CMsgBldgStat::CMsgBldgStat( CBuilding const* pBldg ): CNetCmd( bldg_stat )
{

    ASSERT_VALID( pBldg );

    m_dwID       = pBldg->GetID( );
    m_iPlyrNum   = pBldg->GetOwner( )->GetPlyrNum( );
    m_iBuilt     = pBldg->GetBuiltPer( );
    m_iConstDone = pBldg->GetConstDone( );
    m_iFoundPer  = pBldg->GetFoundPer( );
    m_iSkltnPer  = pBldg->GetSkltnPer( );
    m_iFinalPer  = pBldg->GetFinalPer( );
    m_iType      = pBldg->GetData( )->GetType( );
    m_iFlags     = 0;
    ASSERT_CMD( this );
}

CMsgVehStat::CMsgVehStat( CVehicle const* pVeh ): CNetCmd( veh_stat )
{

    ASSERT_VALID( pVeh );
    TRAP( );

    m_dwID     = pVeh->GetID( );
    m_iPlyrNum = pVeh->GetOwner( )->GetPlyrNum( );
    m_iDamage  = pVeh->GetDamagePer( );
    m_iVehType = pVeh->GetData( )->GetType( );
    m_iFlags   = 0;
    ASSERT_CMD( this );
}

CMsgVehDest::CMsgVehDest( CVehicle const* pVeh ): CNetCmd( veh_dest )
{

    ASSERT_VALID( pVeh );

    m_dwID     = pVeh->GetID( );
    m_iPlyrNum = pVeh->GetOwner( )->GetPlyrNum( );
    m_hexDest  = pVeh->GetHexDest( );
    ASSERT_CMD( this );
}

CMsgRoadDone::CMsgRoadDone( CVehicle const* pVeh ): _CMsgRoad( road_done )
{

    ASSERT_VALID( pVeh );

    m_iPlyrNum = pVeh->GetOwner( )->GetPlyrNum( );
    m_dwID     = pVeh->GetID( );
    m_hexBuild = pVeh->GetHexHead( );
    m_iMode    = street;
    ASSERT_CMD( this );
}

CMsgVehSetDest::CMsgVehSetDest( CVehicle const* pVeh ): CNetCmd( veh_set_dest )
{

    ASSERT_VALID( pVeh );
    TRAP( );

    m_dwID  = pVeh->GetID( );
    m_hex   = pVeh->GetHexDest( );
    m_sub   = pVeh->GetPtDest( );
    m_iSub  = pVeh->GetDestMode( );
    m_iMode = pVeh->GetRouteMode( );
    ASSERT_CMD( this );
}

CMsgVehSetDest::CMsgVehSetDest( DWORD dwID, CHexCoord const& hex, int iMode ): CNetCmd( veh_set_dest )
{

    m_dwID  = dwID;
    m_hex   = hex;
    m_sub   = CSubHex( hex.X( ) * 2, hex.Y( ) * 2 );
    m_iSub  = CVehicle::full;
    m_iMode = iMode;
    ASSERT_CMD( this );
}

CMsgVehSetDest::CMsgVehSetDest( DWORD dwID, CSubHex const& _sub, int iMode ): CNetCmd( veh_set_dest )
{

    m_dwID  = dwID;
    m_hex   = _sub;
    m_sub   = _sub;
    m_iSub  = CVehicle::sub;
    m_iMode = iMode;
    ASSERT_CMD( this );
}

CMsgDestroyUnit::CMsgDestroyUnit( CUnit const* pUnit ): CNetCmd( destroy_unit )
{

    ASSERT_VALID( pUnit );

    m_dwID = pUnit->GetID( );
    ASSERT_CMD( this );
}

CMsgDeleteUnit::CMsgDeleteUnit( CUnit const* pUnit, DWORD dwIDKiller ): CNetCmd( delete_unit )
{

    ASSERT_VALID( pUnit );

    m_dwID        = pUnit->GetID( );
    m_iPlyrNum    = pUnit->GetOwner( )->GetPlyrNum( );
    m_iPlyrKiller = dwIDKiller;
    ASSERT_CMD( this );
}

CMsgAttack::CMsgAttack( DWORD dwShooter, DWORD dwTarget ): CNetCmd( attack )
{

    m_dwShooter = dwShooter;
    m_dwTarget  = dwTarget;
}

CMsgDeployIt::CMsgDeployIt( CVehicle const* pVeh ): CNetCmd( deploy_it )
{

    m_dwID = pVeh->GetID( );
}

CMsgPlyrDying::CMsgPlyrDying( CPlayer const* pPlyr ): CNetCmd( plyr_dying )
{

    m_iPlyrNum = pPlyr->GetPlyrNum( );
}

CMsgPlyrDead::CMsgPlyrDead( CPlayer* pPlyr ): CNetCmd( plyr_dead )
{

    m_pPlyr = pPlyr;
}

CMsgLoadCarrier::CMsgLoadCarrier( CVehicle const* pCargo, CVehicle const* pCarrier ): CNetCmd( load_carrier )
{

    m_dwIDCargo   = pCargo->GetID( );
    m_dwIDCarrier = pCarrier->GetID( );
}

CMsgUnloadCarrier::CMsgUnloadCarrier( CVehicle const* pVeh ): CNetCmd( unload_carrier )
{

    m_dwID = pVeh->GetID( );
}

CMsgSeeUnit::CMsgSeeUnit( CUnit const* pMe, CUnit const* pSpot ): CNetCmd( see_unit )
{

    m_dwIDme     = pMe->GetID( );
    m_iPlyrNumMe = pMe->GetOwner( )->GetPlyrNum( );
    m_hexMe =
        ( pMe->GetUnitType( ) == CUnit::building ) ? ( (CBuilding*)pMe )->GetHex( ) : ( (CVehicle*)pMe )->GetHexHead( );

    m_dwIDspot     = pSpot->GetID( );
    m_iPlyrNumSpot = pSpot->GetOwner( )->GetPlyrNum( );
    m_hexSpot      = ( pSpot->GetUnitType( ) == CUnit::building ) ? ( (CBuilding*)pSpot )->GetHex( )
                                                                  : ( (CVehicle*)pSpot )->GetHexHead( );
}

CMsgUnitAttacked::CMsgUnitAttacked( CUnit const* pMe, CUnit const* pTarget ): CNetCmd( unit_attacked )
{
    // message that a unit was attacked?
    m_dwIDme     = pMe->GetID( );
    m_iPlyrNumMe = pMe->GetOwner( )->GetPlyrNum( );
    m_hexMe =
        ( pMe->GetUnitType( ) == CUnit::building ) ? ( (CBuilding*)pMe )->GetHex( ) : ( (CVehicle*)pMe )->GetHexHead( );

    m_dwIDtarget     = pTarget->GetID( );
    m_iPlyrNumTarget = pTarget->GetOwner( )->GetPlyrNum( );
    m_hexTarget      = ( pTarget->GetUnitType( ) == CUnit::building ) ? ( (CBuilding*)pTarget )->GetHex( )
                                                                      : ( (CVehicle*)pTarget )->GetHexHead( );
}

CMsgBuildCiv::CMsgBuildCiv( CPlayer const* pPlyr, int iBldgNum ): CNetCmd( build_civ )
{

    m_iPlyrNum = pPlyr->GetPlyrNum( );
    m_iBldgNum = iBldgNum;
}

CMsgLoaded::CMsgLoaded( CVehicle const* pVehCarrier, CVehicle const* pCargo ): CNetCmd( unit_loaded )
{

    m_dwIDCarrier = pVehCarrier->GetID( );
    m_dwIDCargo   = pCargo->GetID( );
}

CMsgRepaired::CMsgRepaired( CVehicle const* pVeh ): CNetCmd( unit_repaired )
{

    m_dwIDVeh  = pVeh->GetID( );
    m_iPlyrNum = pVeh->GetOwner( )->GetPlyrNum( );
}

CMsgAiMsg* CMsgAiMsg::Alloc( CPlayer const* pPlyr, CNetCmd const* pMsg, int iLen )
{

    CMsgAiMsg* pRtn   = (CMsgAiMsg*)new char[iLen + sizeof( CMsgAiMsg )];
    pRtn->m_iAllocLen = iLen + sizeof( CMsgAiMsg );
    pRtn->m_bMsg      = CNetCmd::ai_msg;
    pRtn->m_iPlyrNum  = pPlyr->GetPlyrNum( );
    pRtn->m_iLen      = iLen;
    memcpy( pRtn + 1, pMsg, iLen );
    return ( pRtn );
}

CMsgScenario::CMsgScenario( ): CNetCmd( scenario )
{

    m_iScenario = theGame.GetScenario( );
    m_iPlyrHp   = theGame.GetMe( )->GetPlyrNum( );
}

CMsgScenarioAtk::CMsgScenarioAtk( CUnit const* pTarget, int iPlyrAtk, DWORD dwAtk, int iWght ): CNetCmd( scenario_atk )
{

    m_iPlyrHp    = theGame.GetMe( )->GetPlyrNum( );
    m_iPlyrAi    = iPlyrAtk;
    m_dwIDTarget = pTarget->GetID( );
    m_dwIDAtk    = dwAtk;
    m_iWeight    = iWght;
}

CMsgScenarioAtk::CMsgScenarioAtk( CUnit const* pTarget, CPlayer const* pAtk, int iWght ): CNetCmd( scenario_atk )
{

    TRAP( );
    m_iPlyrHp    = theGame.GetMe( )->GetPlyrNum( );
    m_iPlyrAi    = pAtk->GetPlyrNum( );
    m_dwIDTarget = pTarget->GetID( );
    m_dwIDAtk    = 0;
    m_iWeight    = iWght;
}

CMsgOutOfLos::CMsgOutOfLos( CUnit const* pAttacker, CUnit const* pTarget ): CNetCmd( out_of_LOS )
{

    m_dwIDAttacker  = pAttacker->GetID( );
    m_iPlyrAttacker = pAttacker->GetOwner( )->GetPlyrNum( );
    m_dwIDTarget    = pTarget->GetID( );
    m_iPlyrTarget   = pTarget->GetOwner( )->GetPlyrNum( );
};

CMsgSetRelations::CMsgSetRelations( CPlayer const* pPlyrSet, CPlayer const* pPlyrGet, int iLevel )
    : CNetCmd( set_relations )
{

    m_iPlyrNumSet = pPlyrSet->GetPlyrNum( );
    m_iPlyrNumGet = pPlyrGet->GetPlyrNum( );
    m_iLevel      = iLevel;
}

CMsgBldgMat::CMsgBldgMat( CUnit* pUnit, BOOL bTotal ): CNetCmd( bldg_materials )
{

    m_dwID = pUnit->GetID( );

    for ( int iInd = 0; iInd < CMaterialTypes::num_types; iInd++ )
        if ( bTotal )
            m_aiMat[iInd] = pUnit->GetStore( iInd );
        else
            m_aiMat[iInd] = pUnit->GetStoreDiff( iInd, TRUE );

    m_bTotal = bTotal;
}

CMsgGameSpeed::CMsgGameSpeed( int iSpeed ): CNetCmd( game_speed )
{

    if ( theGame.HaveHP( ) )
        m_iPlyrNum = theGame.GetMe( )->GetPlyrNum( );
    else
        m_iPlyrNum = -1;
    m_iSpeed = iSpeed;
}

CMsgNewServer::CMsgNewServer( CPlayer const* pPlyr ): CNetCmd( cmd_new_server )
{

    m_iPlyrNum = pPlyr->GetPlyrNum( );
}

CMsgGiveUnit::CMsgGiveUnit( CUnit const* pUnit, CPlayer const* pPlyr ): CNetCmd( give_unit )
{

    m_iPlyrNum = pPlyr->GetPlyrNum( );
    m_dwID     = pUnit->GetID( );
    for ( int iInd = 0; iInd < CMaterialTypes::num_types; iInd++ ) m_aiStore[iInd] = pUnit->GetStore( iInd );
}

CMsgCancelLoad::CMsgCancelLoad( int netId ): CNetCmd( cancel_load )
{
    m_iNetNum = netId;
}

CMsgPauseMsg::CMsgPauseMsg( BOOL bPause ): CNetCmd( pause_messages )
{

    if ( theGame.HaveHP( ) )
        m_iPlyrNum = theGame.GetMe( )->GetPlyrNum( );
    else
        m_iPlyrNum = 0;
    m_bPause = bPause;
}

int CMsgVehCompLoc::AddVeh( CVehicle* pVeh )
{

    m_aMVCLE[m_iNumMsgs] = *pVeh;
    m_iNumMsgs++;
    return m_iNumMsgs;
}

CMsgVehLoc::CMsgVehLoc( CMsgVehCompLocElem const* pElem ): _CMsgVehGo( veh_loc )
{

    m_ptDest     = CSubHex( pElem->m_wDestX, pElem->m_wDestY );
    m_ptNext     = CSubHex( pElem->m_wNextX, pElem->m_wNextY );
    m_ptHead     = CSubHex( pElem->m_wHeadX, pElem->m_wHeadY );
    m_ptTail     = CSubHex( pElem->m_wTailX, pElem->m_wTailY );
    // These fields were encoded in hex coordinates, not subhex coordinates.
    m_hexNext    = CHexCoord( pElem->m_wHexNextX, pElem->m_wHexNextY );
    m_hexDest    = CHexCoord( pElem->m_wHexDestX, pElem->m_wHexDestY );
    m_dwID       = pElem->m_dwID;
    m_iPlyrNum   = 0;
    m_iDir       = pElem->m_bDir;
    m_iTurretDir = pElem->m_bTurretDir;
    m_iXadd      = pElem->m_cXadd;
    m_iYadd      = pElem->m_cYadd;
    m_iDadd      = pElem->m_cDadd;
    m_iTadd      = pElem->m_cTadd;
    m_iMode      = pElem->m_bMode;
    m_iStepsLeft = pElem->m_bStepsLeft;
    m_iSpeed     = pElem->m_bSpeed;

    m_iOwn     = pElem->m_bFlags & CMsgVehCompLocElem::_own;
    m_bOnWater = pElem->m_bFlags & CMsgVehCompLocElem::_on_water;
}

// clamp helper for the compact encoder below
static inline int xClampLoc( int i, int iLo, int iHi )
{
    return ( i < iLo ) ? iLo : ( ( i > iHi ) ? iHi : i );
}

const CMsgVehCompLocElem CMsgVehCompLocElem::operator=( CVehicle const& src )
{
    // 1996 range TRAPs retired (EN_TRAP_REMOVED class): one out-of-range
    // field (609 - a bypassing writer, producer unconvicted; soak94 crash,
    // full dump 20260716_080334) killed a war game 45 min in. Encode with
    // wrap/clamp instead (worst case: a one-step visual stutter on ONE
    // vehicle) and log EVERY raw field so the next occurrence NAMES its
    // producer - the evidence the dump alone could not give.
    {
        int iTur = src.GetTurret( ) ? src.GetTurret( )->GetDir( ) : 0;
        if ( ( iTur < 0 || 256 <= iTur ) || ( src.m_iDir < 0 || 256 <= src.m_iDir ) ||
             ( src.m_iXadd < -127 || 127 <= src.m_iXadd ) || ( src.m_iYadd < -127 || 127 <= src.m_iYadd ) ||
             ( src.m_iDadd < -127 || 127 <= src.m_iDadd ) || ( src.m_iTadd < -127 || 127 <= src.m_iTadd ) ||
             ( src.m_iStepsLeft < 0 || 256 <= src.m_iStepsLeft ) || ( src.m_iSpeed < 0 || 256 <= src.m_iSpeed ) )
        {
            EN_TRAP_REMOVED( "CompLocElem: field out of encoding range - clamped (producer probe below)" );
#if defined(_WIN32)
            char szL[224];
            sprintf( szL,
                     "[COMPLOC-RANGE] veh %lu dir %d tur %d adds %d/%d/%d/%d steps %d speed %d mode %d ev %d\n",
                     (unsigned long)src.GetID( ), src.m_iDir, iTur, src.m_iXadd, src.m_iYadd, src.m_iDadd,
                     src.m_iTadd, src.m_iStepsLeft, src.m_iSpeed, src.GetRouteMode( ), src.GetEvent( ) );
            OutputDebugStringA( szL );
#endif
        }
    }

    m_dwID      = src.GetID( );
    m_wDestX    = (WORD)src.m_ptDest.x;
    m_wDestY    = (WORD)src.m_ptDest.y;
    m_wNextX    = (WORD)src.m_ptNext.x;
    m_wNextY    = (WORD)src.m_ptNext.y;
    m_wHeadX    = (WORD)src.m_ptHead.x;
    m_wHeadY    = (WORD)src.m_ptHead.y;
    m_wTailX    = (WORD)src.m_ptTail.x;
    m_wTailY    = (WORD)src.m_ptTail.y;
    m_wHexNextX = (WORD)src.m_hexNext.X( );
    m_wHexNextY = (WORD)src.m_hexNext.Y( );
    m_wHexDestX = (WORD)src.m_hexDest.X( );
    m_wHexDestY = (WORD)src.m_hexDest.Y( );
    m_bDir      = (BYTE)( src.m_iDir & 0xFF );  // directions wrap
    if ( src.GetTurret( ) )
        m_bTurretDir = (BYTE)( src.GetTurret( )->GetDir( ) & 0xFF );
    m_cXadd      = (signed char)xClampLoc( src.m_iXadd, -127, 127 );
    m_cYadd      = (signed char)xClampLoc( src.m_iYadd, -127, 127 );
    m_cDadd      = (signed char)xClampLoc( src.m_iDadd, -127, 127 );
    m_cTadd      = (signed char)xClampLoc( src.m_iTadd, -127, 127 );
    m_bMode      = (BYTE)src.GetRouteMode( );
    m_bStepsLeft = (BYTE)xClampLoc( src.m_iStepsLeft, 0, 255 );
    m_bSpeed     = (BYTE)xClampLoc( src.m_iSpeed, 0, 255 );

    m_bFlags = src.GetHexOwnership( ) ? _own : 0;
    if ( src.IsOnWater( ) )
        m_bFlags |= _on_water;

    return ( *this );
}

int CMsgCompUnitDamage::AddUnit( CUnit* pUnit, int iDam )
{

    m_aMCUDE[m_iNumMsgs].m_dwID     = pUnit->GetID( );
    m_aMCUDE[m_iNumMsgs].m_dwKiller = pUnit->GetLastShooter( );
    m_aMCUDE[m_iNumMsgs].m_wDamage  = iDam;
    m_iNumMsgs++;
    return m_iNumMsgs;
}

int CMsgCompUnitSetDamage::AddUnit( CUnit* pUnit )
{

    m_aMCUDE[m_iNumMsgs].m_dwID     = pUnit->GetID( );
    m_aMCUDE[m_iNumMsgs].m_dwKiller = pUnit->GetLastShooter( );
    m_aMCUDE[m_iNumMsgs].m_wDamage  = pUnit->GetDamagePoints( );
    m_iNumMsgs++;
    return m_iNumMsgs;
}

int CMsgShoot::AddShot( CUnit const* pUnit, CUnit const* pTarget, CMapLoc const& mlDest, int iShots )
{

    m_aMSE[m_iNumMsgs].m_dwID       = pUnit->GetID( );
    m_aMSE[m_iNumMsgs].m_dwIDTarget = pTarget->GetID( );
    m_aMSE[m_iNumMsgs].m_wDestX     = mlDest.x;
    m_aMSE[m_iNumMsgs].m_wDestY     = mlDest.y;
    m_aMSE[m_iNumMsgs].m_wNumShots  = (WORD)iShots;

    m_iNumMsgs++;
    return m_iNumMsgs;
}

CNetAiGpf::CNetAiGpf( CPlayer const* pPlyr ): CNetCmd( ai_gpf_takeover )
{

    TRAP( );
    m_iPlyrNum = pPlyr->GetPlyrNum( );
}

CNetRsrchDisc::CNetRsrchDisc( CPlayer const* pPlyr, int iRsrch ): CNetCmd( research_disc )
{

    m_iPlyrNum = pPlyr->GetPlyrNum( );
    m_iRsrch   = pPlyr->GetRsrchItem( );
}

CNetEdictToggle::CNetEdictToggle( CPlayer const* pPlyr, int iEdict, bool bOn ): CNetCmd( edict_toggle )
{
    m_iPlyrNum = pPlyr->GetPlyrNum( );
    m_iEdict   = iEdict;
    m_bOn      = bOn ? 1 : 0;
}

CNetBldgDmgMult::CNetBldgDmgMult( CPlayer const* pPlyr, int iPermille ): CNetCmd( bldg_dmg_mult )
{
    m_iPlyrNum  = pPlyr->GetPlyrNum( );
    m_iPermille = iPermille;
}

CNetHexRetype::CNetHexRetype( CHexCoord hex, int iType ): CNetCmd( hex_retype )
{
    m_iX    = hex.X( );
    m_iY    = hex.Y( );
    m_iType = iType;
    ASSERT_CMD( this );
}

CNetNeedSaveInfo::CNetNeedSaveInfo( CPlayer const* pPlyr ): CNetCmd( need_save_info )
{

    m_iPlyrNum = pPlyr->GetPlyrNum( );
}

CNetSaveInfo::CNetSaveInfo( CPlayer const* pPlyr ): CNetCmd( save_info )
{

    m_iPlyrNum   = pPlyr->GetPlyrNum( );
    m_iPplBldg   = pPlyr->GetPplBldg( );
    m_iPplVeh    = pPlyr->GetPplVeh( );
    m_iFood      = pPlyr->GetFood( );
    m_iGas       = pPlyr->GetGasHave( );
    m_iRsrchItem = pPlyr->GetRsrchItem( );
    if ( m_iRsrchItem > 0 )
    {
        TRAP( );
        m_iPtsDiscovered = ( ( (CPlayer*)pPlyr )->GetRsrch( m_iRsrchItem ) ).m_iPtsDiscovered;
    }
}


#ifdef _DEBUG
void CNetReady::AssertValid( ) const
{

    ASSERT( m_bMsg == cmd_ready );
    ASSERT( m_iPlyrNum > 0 );
}

void CNetYouAre::AssertValid( ) const
{

    ASSERT( m_bMsg == cmd_you_are );
}

void CNetPlayer::AssertValid( ) const
{

    ASSERT( m_bMsg == cmd_player );
    ASSERT( (unsigned)m_iLen >= sizeof( CNetPlayer ) + strlen( m_sName ) + 1 );
}

void CNetStart::AssertValid( ) const
{

    ASSERT( m_bMsg == cmd_start );
}

void _CMsgVeh::AssertValid( ) const
{

    if ( ( m_dwID != 0 ) && ( theGame.AmServer( ) ) )
        ASSERT( ( 0 < m_dwID ) && ( m_dwID < theGame.GetNextID( ) ) );
    ASSERT( ( 0 <= m_iType ) && ( m_iType < theTransports.GetNumTransports( ) ) );
    ASSERT_VALID_STRUCT( &m_ptHead );
    ASSERT_VALID_STRUCT( &m_ptTail );
    ASSERT_HEX_COORD( &m_hexDest );
    ASSERT( ( 0 <= m_iRouteMode ) && ( m_iRouteMode < CVehicle::num_mode ) );
}

void _CMsgBldg::AssertValid( ) const
{

    if ( ( m_dwIDBldg != 0 ) && ( theGame.AmServer( ) ) )
        ASSERT( ( 0 < m_dwIDBldg ) && ( m_dwIDBldg < theGame.GetNextID( ) ) );
    if ( ( m_dwIDVeh != 0 ) && ( theGame.AmServer( ) ) )
        ASSERT( ( 0 < m_dwIDVeh ) && ( m_dwIDVeh < theGame.GetNextID( ) ) );
    ASSERT_HEX_COORD( &m_hexBldg );
    ASSERT( ( 0 <= m_iDir ) && ( m_iDir <= 3 ) );
    ASSERT( ( 0 <= m_iType ) && ( m_iType < theStructures.GetNumBuildings( ) ) );
}

void _CMsgRoad::AssertValid( ) const
{

    if ( theGame.AmServer( ) )
        ASSERT( ( 0 < m_dwID ) && ( m_dwID < theGame.GetNextID( ) ) );
    ASSERT( ( m_iMode == one_hex ) || ( m_iMode == street ) );
    ASSERT_HEX_COORD( &m_hexBuild );
}

void _CMsgVehGo::AssertValid( ) const
{

    CVehicle* pVeh = theVehicleMap.GetVehicle( m_dwID );
    ASSERT( pVeh != NULL );
    ASSERT( m_iPlyrNum == pVeh->GetOwner( )->GetPlyrNum( ) );
    ASSERT_HEX_COORD( &m_hexNext );
    ASSERT_HEX_COORD( &m_hexDest );
    ASSERT_VALID_STRUCT( &m_ptNext );
    ASSERT_VALID_STRUCT( &m_ptHead );
    ASSERT_VALID_STRUCT( &m_ptTail );
    ASSERT( m_hexDest.SameHex( m_ptDest ) );
}

#ifdef BUGBUG
void _CMsgDamage::AssertValid( ) const
{

    if ( theGame.AmServer( ) )
    {
        ASSERT( ( 0 <= m_dwIDDamage ) && ( m_dwIDDamage < theGame.GetNextID( ) ) );
        ASSERT( ( 0 <= m_dwIDShoot ) && ( m_dwIDShoot < theGame.GetNextID( ) ) );
    }
    ASSERT( ( ::_GetUnit( m_dwIDTarget ) == NULL ) ||
            ( m_iPlyrTarget == ::_GetUnit( m_dwIDTarget )->GetOwner( )->GetPlyrNum( ) ) );
    ASSERT( ( ::_GetUnit( m_dwIDDamage ) == NULL ) ||
            ( m_iPlyrDamage == ::_GetUnit( m_dwIDDamage )->GetOwner( )->GetPlyrNum( ) ) );
    ASSERT( ( ::_GetUnit( m_dwIDShoot ) == NULL ) ||
            ( m_iPlyrShoot == ::_GetUnit( m_dwIDShoot )->GetOwner( )->GetPlyrNum( ) ) );

    CUnit* pShoot = ::_GetUnit( m_dwIDShoot );
    if ( pShoot != NULL )
    {
        int x = CMapLoc::Diff( pShoot->GetMapLoc( ).x - m_mlDest.x );
#ifndef _GG
        ASSERT( ( -MAX_HEX_HT * 16 < x ) && ( x < MAX_HEX_HT * 16 ) );
#endif
        int y = CMapLoc::Diff( pShoot->GetMapLoc( ).y - m_mlDest.y );
        ASSERT( ( -MAX_HEX_HT * 16 < y ) && ( y < MAX_HEX_HT * 16 ) );
    }
}
#endif

void CMsgPlaceBldg::AssertValid( ) const
{

    ASSERT( ( m_bMsg == place_bldg ) || ( m_bMsg == err_place_bldg ) );

    _CMsgBldg::AssertValid( );
}

void CMsgPlaceVeh::AssertValid( ) const
{

    ASSERT( m_bMsg == place_veh );

    _CMsgVeh::AssertValid( );
}

void CMsgBuildBldg::AssertValid( ) const
{

    ASSERT( ( m_bMsg == build_bldg ) || ( m_bMsg == err_build_bldg ) );
    _CMsgBldg::AssertValid( );

    if ( theGame.AmServer( ) )
        ASSERT( ( 0 <= m_dwIDBldg ) && ( m_dwIDBldg < theGame.GetNextID( ) ) );
}

void CMsgBuildVeh::AssertValid( ) const
{

    ASSERT( m_bMsg == build_veh );
    if ( theGame.AmServer( ) )
        ASSERT( ( 0 < m_dwID ) && ( m_dwID < theGame.GetNextID( ) ) );
    ASSERT( ( 0 <= m_iVehType ) && ( m_iVehType < theTransports.GetNumTransports( ) ) );
}

void CMsgBuildRoad::AssertValid( ) const
{
    // 67 is err_build_road
    // is that .. valid? a valid error message?
    ASSERT( m_bMsg == build_road  || m_bMsg == err_build_road);

    _CMsgRoad::AssertValid( );
}

void CMsgVehGoto::AssertValid( ) const
{

    ASSERT( ( m_bMsg == veh_goto ) || ( m_bMsg == err_veh_goto ) || ( m_bMsg == err_veh_traffic ) );

    _CMsgVehGo::AssertValid( );
}

void CMsgVehLoc::AssertValid( ) const
{

    ASSERT( m_bMsg == veh_loc );

    _CMsgVehGo::AssertValid( );
}

void CMsgTransMat::AssertValid( ) const
{

    ASSERT( m_bMsg == trans_mat );
    if ( theGame.AmServer( ) )
    {
        ASSERT( ( 0 < m_dwIDSrc ) && ( m_dwIDSrc < theGame.GetNextID( ) ) );
        ASSERT( ( 0 < m_dwIDDest ) && ( m_dwIDDest < theGame.GetNextID( ) ) );
    }
}

void CMsgUnitControl::AssertValid( ) const
{

    ASSERT( m_bMsg == unit_control );
    if ( theGame.AmServer( ) )
        ASSERT( ( 0 < m_dwID ) && ( m_dwID < theGame.GetNextID( ) ) );
    ASSERT( ( 0 <= m_cCmd ) && ( m_cCmd < num_cmds ) );
}

void CMsgUnitDamage::AssertValid( ) const
{

    // BUGBUG	_CMsgDamage::AssertValid ();

    ASSERT( m_bMsg == unit_damage );
}

void CMsgBldgNew::AssertValid( ) const
{

    ASSERT( m_bMsg == bldg_new );
    // BUGBUG	_CMsgBldg::AssertValid ();

    if ( theGame.AmServer( ) )
        ASSERT( ( 0 <= m_dwIDBldg ) && ( m_dwIDBldg < theGame.GetNextID( ) ) );
}

void CMsgBldgStat::AssertValid( ) const
{

    ASSERT( m_bMsg == bldg_stat );
    if ( theGame.AmServer( ) )
        ASSERT( ( 0 < m_dwID ) && ( m_dwID < theGame.GetNextID( ) ) );
    // The building may not exist on this side YET — its create message can still
    // be queued ahead of this stat update — so guard the lookup (matches the
    // ==NULL|| pattern the sibling AssertValid methods use). Dereferencing the
    // missing building here turned a debug sanity check into a hard crash at the
    // start of a network game.
    ASSERT( ( theBuildingMap.GetBldg( m_dwID ) == NULL ) ||
            ( m_iPlyrNum == theBuildingMap.GetBldg( m_dwID )->GetOwner( )->GetPlyrNum( ) ) );
    ASSERT( ( 0 <= m_iBuilt ) && ( m_iBuilt <= 100 ) );
}

void CMsgVehNew::AssertValid( ) const
{

    ASSERT( m_bMsg == veh_new );

    _CMsgVeh::AssertValid( );
}

void CMsgVehStat::AssertValid( ) const
{

    ASSERT( m_bMsg == veh_stat );
    if ( theGame.AmServer( ) )
        ASSERT( ( 0 < m_dwID ) && ( m_dwID < theGame.GetNextID( ) ) );
    ASSERT( m_iPlyrNum == theVehicleMap.GetVehicle( m_dwID )->GetOwner( )->GetPlyrNum( ) );
    ASSERT( ( 0 <= m_iDamage ) && ( m_iDamage <= 100 ) );
    ASSERT( m_iFlags != 0 );
}

void CMsgVehDest::AssertValid( ) const
{

    ASSERT( m_bMsg == veh_dest );
    if ( theGame.AmServer( ) )
        ASSERT( ( 0 < m_dwID ) && ( m_dwID < theGame.GetNextID( ) ) );
    ASSERT( m_iPlyrNum == theVehicleMap.GetVehicle( m_dwID )->GetOwner( )->GetPlyrNum( ) );
    ASSERT_HEX_COORD( &m_hexDest );
}

void CNetEdictToggle::AssertValid( ) const
{

    ASSERT( m_bMsg == edict_toggle );
    ASSERT( ( 0 <= m_iEdict ) && ( m_iEdict < EDICT_COUNT ) );
    ASSERT( ( m_bOn == 0 ) || ( m_bOn == 1 ) );
}

void CNetBldgDmgMult::AssertValid( ) const
{

    ASSERT( m_bMsg == bldg_dmg_mult );
    ASSERT( ( 0 <= m_iPermille ) && ( m_iPermille <= 1000 ) );
}

void CNetHexRetype::AssertValid( ) const
{

    ASSERT( m_bMsg == hex_retype );
    // Only ever a clear-cut today; the RX side whitelists the same value.
    ASSERT( m_iType == CHex::plain );
    // netcmd.cpp already includes terrain.inl, so the live map dimensions are reachable here.
    // m_eX / m_eY are EXCLUSIVE (CGameMap::_GetHex asserts x < m_eX), so use <, not <=.
    ASSERT( ( 0 <= m_iX ) && ( m_iX < theMap.GetSize( ).cx ) );
    ASSERT( ( 0 <= m_iY ) && ( m_iY < theMap.GetSize( ).cy ) );
}

void CMsgRoadNew::AssertValid( ) const
{

    ASSERT( m_bMsg == road_new );

    _CMsgRoad::AssertValid( );
}

void CMsgRoadDone::AssertValid( ) const
{

    ASSERT( m_bMsg == road_done );

    _CMsgRoad::AssertValid( );
}

void CMsgUnitSetDamage::AssertValid( ) const
{

    // BUGBUG	_CMsgDamage::AssertValid ();

    ASSERT( m_bMsg == unit_set_damage );
}

void CMsgVehSetDest::AssertValid( ) const
{

    ASSERT( m_bMsg == veh_set_dest );
    if ( theGame.AmServer( ) )
        ASSERT( ( 0 < m_dwID ) && ( m_dwID < theGame.GetNextID( ) ) );
    ASSERT_HEX_COORD( &m_hex );
    ASSERT_VALID_STRUCT( &m_sub );
}

void CMsgDestroyUnit::AssertValid( ) const
{

    ASSERT( ( m_bMsg == destroy_unit ) || ( m_bMsg == unit_destroying ) || ( m_bMsg == stop_destroy_unit ) ||
            ( m_bMsg == stop_unit_destroying ) );
    if ( theGame.AmServer( ) )
        ASSERT( ( 0 < m_dwID ) && ( m_dwID < theGame.GetNextID( ) ) );
}

void CMsgDeleteUnit::AssertValid( ) const
{

    ASSERT( m_bMsg == delete_unit );
    if ( theGame.AmServer( ) )
        ASSERT( ( 0 < m_dwID ) && ( m_dwID < theGame.GetNextID( ) ) );
    CUnit* pUnit = ::_GetUnit( m_dwID );
    ASSERT( ( pUnit == NULL ) || ( m_iPlyrNum == pUnit->GetOwner( )->GetPlyrNum( ) ) );
}

void CMsgAttack::AssertValid( ) const
{

    ASSERT( m_bMsg == attack );
}

void CMsgUnitAttacked::AssertValid( ) const
{

    ASSERT( m_bMsg == unit_attacked );

    if ( theGame.AmServer( ) )
    {
        ASSERT( ( 0 < m_dwIDme ) && ( m_dwIDme < theGame.GetNextID( ) ) );
        ASSERT( ( 0 < m_dwIDtarget ) && ( m_dwIDtarget < theGame.GetNextID( ) ) );
    }
    ASSERT_HEX_COORD( &m_hexMe );
    ASSERT_HEX_COORD( &m_hexTarget );
}

void CMsgSeeUnit::AssertValid( ) const
{

    ASSERT( m_bMsg == see_unit );

    if ( theGame.AmServer( ) )
    {
        ASSERT( ( 0 < m_dwIDme ) && ( m_dwIDme < theGame.GetNextID( ) ) );
        ASSERT( ( 0 < m_dwIDspot ) && ( m_dwIDspot < theGame.GetNextID( ) ) );
    }
    ASSERT_HEX_COORD( &m_hexMe );
    ASSERT_HEX_COORD( &m_hexSpot );
}

void CNetCmd::AssertMsgValid( ) const
{

    switch ( m_bMsg )
    {
    case cmd_ready:
        ( (CNetReady*)this )->AssertValid( );
        break;
    case cmd_you_are:
        ( (CNetYouAre*)this )->AssertValid( );
        break;
    case cmd_player:
        ( (CNetPlayer*)this )->AssertValid( );
        break;
    case cmd_start:
        ( (CNetStart*)this )->AssertValid( );
        break;

    case place_veh:
        ( (CMsgPlaceVeh*)this )->AssertValid( );
        break;
    case veh_new:
        ( (CMsgVehNew*)this )->AssertValid( );
        break;

    case bldg_new:
        ( (CMsgBldgNew*)this )->AssertValid( );
        break;
    case place_bldg:
    case err_place_bldg:
        ( (CMsgPlaceBldg*)this )->AssertValid( );
        break;
    case build_bldg:
    case err_build_bldg:
        ( (CMsgBuildBldg*)this )->AssertValid( );
        break;

    case build_veh:
    case err_build_veh:
        ( (CMsgBuildVeh*)this )->AssertValid( );
        break;
    case veh_loc:
        ( (CMsgVehLoc*)this )->AssertValid( );
        break;
    case veh_goto:
    case err_veh_goto:
    case err_veh_traffic:
        ( (CMsgVehGoto*)this )->AssertValid( );
        break;

    case trans_mat:
        ( (CMsgTransMat*)this )->AssertValid( );
        break;

    case bldg_stat:
        ( (CMsgBldgStat*)this )->AssertValid( );
        break;
    case veh_stat:
        ( (CMsgVehStat*)this )->AssertValid( );
        break;
    case veh_dest:
        ( (CMsgVehDest*)this )->AssertValid( );
        break;
    case veh_set_dest:
        ( (CMsgVehSetDest*)this )->AssertValid( );
        break;

    case build_road:
    case err_build_road:
        ( (CMsgBuildRoad*)this )->AssertValid( );
        break;
    case road_new:
        ( (CMsgRoadNew*)this )->AssertValid( );
        break;
    case road_done:
        ( (CMsgRoadDone*)this )->AssertValid( );
        break;

    case unit_damage:
        ( (CMsgUnitDamage*)this )->AssertValid( );
        break;
    case unit_set_damage:
        ( (CMsgUnitSetDamage*)this )->AssertValid( );
        break;

    case destroy_unit:
    case unit_destroying:
    case stop_destroy_unit:
    case stop_unit_destroying:
        ( (CMsgDestroyUnit*)this )->AssertValid( );
        break;

    case delete_unit:
        ( (CMsgDeleteUnit*)this )->AssertValid( );
        break;

    case attack:
        ( (CMsgAttack*)this )->AssertValid( );
        break;
    case unit_attacked:
        ( (CMsgUnitAttacked*)this )->AssertValid( );
        break;
    case see_unit:
        ( (CMsgSeeUnit*)this )->AssertValid( );
        break;

    case ipc_msg:
    case deploy_it:
    case set_rsrch:
    case load_carrier:
    case unload_carrier:
    case cmd_init_done:
    case cmd_play:
    case cmd_plyr_status:
    case cmd_to_ai:
    case cmd_to_hp:
    case unit_control:
    case cmd_chat:
    case cmd_enum_plyrs:
    case cmd_plyr_join:
    case cmd_select_plyr:
    case cmd_select_ok:
    case cmd_select_not_ok:
    case cmd_plyr_taken:
    case repair_veh:
    case repair_bldg:
    case ai_msg:
    case cmd_pause:
    case cmd_resume:
    case plyr_dying:
    case plyr_dead:
    case scenario:
    case scenario_atk:
    case unit_loaded:
    case unit_repaired:
    case unit_repair:
    case unit_set_repair:
    case build_civ:
    case out_of_LOS:
    case build_bridge:
    case bridge_new:
    case bridge_done:
    case err_build_bridge:
    case set_relations:
    case shoot_gun:
    case set_time:
    case start_file:
    case ai_gpf_takeover:
    case need_save_info:
    case save_info:
    case research_disc:
        break;

    case edict_toggle:
        ( (CNetEdictToggle*)this )->AssertValid( );
        break;

    case hex_retype:
        ( (CNetHexRetype*)this )->AssertValid( );
        break;

    case bldg_dmg_mult:
        ( (CNetBldgDmgMult*)this )->AssertValid( );
        break;

    default:
        
       // ASSERT( FALSE );

        // 85 is veh_comp_loc
#ifdef LOGGINGON
       int  value = m_bMsg;
       char buf[64];
       sprintf( buf, "Unhandled event! %d\n", value );
       OutputDebugStringA( buf );

#endif
        break;
    }
}

#endif

// TRUE if a NUL ends the text at psz before pEnd (the end of what arrived).
static BOOL TextEndsBefore( const char* psz, const char* pEnd )
{
    return ( pEnd > psz ) && ( memchr( psz, 0, pEnd - psz ) != NULL );
}

// TRUE if a cbAvail-byte buffer is big enough to be read as this message type.
// Per-type minimum = sizeof of the concrete struct (variable-tail messages like
// CNetPlayer/the comp_* groups still need at least their base struct). Every type
// with a sender must be listed: the default below denies unlisted types outright.
// NOT _DEBUG-gated: Release
// handlers do the same struct reads.
//
// Why (2026-07-01, first 3-platform MP game): a short non-game datagram whose
// first payload byte decoded as veh_new reached CGame::AddToQueue, where
// AssertMsgValid read a full CMsgVehNew from a ~10-byte buffer -> OOB read ->
// SIGSEGV that killed the mac and linux clients mid-game (Windows' allocator
// happened to tolerate the same read). 3/3 reproducible, same faulting address.
BOOL CNetCmd::FitsBuffer( int cbAvail ) const
{
    int cbNeed;

    switch ( m_bMsg )
    {
    case cmd_ready:            cbNeed = sizeof( CNetReady ); break;
    case cmd_you_are:          cbNeed = sizeof( CNetYouAre ); break;
    case cmd_start:            cbNeed = sizeof( CNetStart ); break;

    // Variable length, same rule as cmd_plyr_join below: the fixed fields fit, the sender's
    // m_iLen is no less than them and no more than arrived, and the text ends inside m_iLen.
    // AllocPlayer sends sizeof + strlen( name ) + 1; CNetChat::Alloc sends sizeof +
    // strlen( text ) + 1, and the VP_READDATA chat path reads it too.
    case cmd_player: {
        if ( cbAvail < (int)sizeof( CNetPlayer ) ) return FALSE;
        const CNetPlayer* pPlr = (const CNetPlayer*)this;
        if ( pPlr->m_iLen < (int)sizeof( CNetPlayer ) || pPlr->m_iLen > cbAvail ) return FALSE;
        if ( !TextEndsBefore( pPlr->m_sName, (const char*)pPlr + pPlr->m_iLen ) ) return FALSE;
        cbNeed = pPlr->m_iLen;
        break;
    }
    case cmd_chat: {
        if ( cbAvail < (int)sizeof( CNetChat ) ) return FALSE;
        const CNetChat* pChat = (const CNetChat*)this;
        if ( pChat->m_iLen < (int)sizeof( CNetChat ) || pChat->m_iLen > cbAvail ) return FALSE;
        if ( !TextEndsBefore( pChat->m_sMsg, (const char*)pChat + pChat->m_iLen ) ) return FALSE;
        cbNeed = pChat->m_iLen;
        break;
    }
    // cmd_to_hp has no sender and no m_iLen; its handler still reads m_sName.
    case cmd_to_hp: {
        if ( cbAvail < (int)sizeof( CNetToHp ) ) return FALSE;
        const CNetToHp* pHp = (const CNetToHp*)this;
        if ( !TextEndsBefore( pHp->m_sName, (const char*)pHp + cbAvail ) ) return FALSE;
        cbNeed = sizeof( CNetToHp );
        break;
    }
    // CMsgIPC::ToBuf sends sizeof( CMsgIPCWire ) + message + NUL + subject + NUL + 2, and
    // SDL2Mail_HandleIncoming reads both strings from the tail.
    case ipc_msg: {
        if ( cbAvail < (int)sizeof( CMsgIPCWire ) ) return FALSE;
        const char* pEnd     = (const char*)this + cbAvail;
        const char* pMessage = (const char*)this + sizeof( CMsgIPCWire );
        if ( !TextEndsBefore( pMessage, pEnd ) ) return FALSE;
        if ( !TextEndsBefore( pMessage + strlen( pMessage ) + 1, pEnd ) ) return FALSE;
        cbNeed = sizeof( CMsgIPCWire );
        break;
    }
    // ai_msg wraps another record for an AI on the host: PostClientToClient sends
    // m_iAllocLen = sizeof( CMsgAiMsg ) + m_iLen, and the host hands the m_iLen inner
    // bytes to the AI, which casts them by their own type. So the inner record must fit
    // as itself.
    case ai_msg: {
        if ( cbAvail < (int)sizeof( CMsgAiMsg ) ) return FALSE;
        const CMsgAiMsg* pAi = (const CMsgAiMsg*)this;
        if ( pAi->m_iLen < (int)sizeof( CNetCmd ) || pAi->m_iLen > cbAvail - (int)sizeof( CMsgAiMsg ) ) return FALSE;
        if ( !( (const CNetCmd*)( pAi + 1 ) )->FitsBuffer( pAi->m_iLen ) ) return FALSE;
        cbNeed = (int)sizeof( CMsgAiMsg ) + pAi->m_iLen;
        break;
    }

    case place_veh:            cbNeed = sizeof( CMsgPlaceVeh ); break;
    case veh_new:              cbNeed = sizeof( CMsgVehNew ); break;
    case bldg_new:             cbNeed = sizeof( CMsgBldgNew ); break;
    case place_bldg:
    case err_place_bldg:       cbNeed = sizeof( CMsgPlaceBldg ); break;
    case build_bldg:
    case err_build_bldg:       cbNeed = sizeof( CMsgBuildBldg ); break;
    case build_veh:
    case err_build_veh:        cbNeed = sizeof( CMsgBuildVeh ); break;
    case veh_loc:              cbNeed = sizeof( CMsgVehLoc ); break;
    case veh_goto:
    case err_veh_goto:
    case err_veh_traffic:      cbNeed = sizeof( CMsgVehGoto ); break;
    case trans_mat:            cbNeed = sizeof( CMsgTransMat ); break;
    case bldg_stat:            cbNeed = sizeof( CMsgBldgStat ); break;
    case veh_stat:             cbNeed = sizeof( CMsgVehStat ); break;
    case veh_dest:             cbNeed = sizeof( CMsgVehDest ); break;
    case veh_set_dest:         cbNeed = sizeof( CMsgVehSetDest ); break;
    case build_road:
    case err_build_road:       cbNeed = sizeof( CMsgBuildRoad ); break;
    case road_new:             cbNeed = sizeof( CMsgRoadNew ); break;
    case road_done:            cbNeed = sizeof( CMsgRoadDone ); break;
    // MUST be listed with its true size: the default denies unlisted types outright,
    // and the concrete struct size is what makes a truncated record of this type fail
    // validation instead of the RX cast reading m_iPlyrNum/m_iEdict/m_bOn off the end of the buffer (BUGS #98).
    case edict_toggle:         cbNeed = sizeof( CNetEdictToggle ); break;
    // MUST be listed with its true size: the default denies unlisted types outright,
    // and the concrete struct size is what makes a truncated record of this type fail
    // validation instead of the RX cast reading m_iX/m_iY/m_iType off the end of the buffer.
    case hex_retype:           cbNeed = sizeof( CNetHexRetype ); break;
    // MUST be listed with its true size: the default denies unlisted types outright,
    // and the concrete struct size is what makes a truncated record of this type fail
    // validation instead of the RX cast reading m_iPlyrNum/m_iPermille off the end of the buffer.
    case bldg_dmg_mult:        cbNeed = sizeof( CNetBldgDmgMult ); break;
    // MUST be listed, same reason: save_info went from 40 to 44 bytes at save release 9,
    // so a short (pre-9 peer) record must be refused, not read 4 bytes past its end.
    case need_save_info:       cbNeed = sizeof( CNetNeedSaveInfo ); break;
    case save_info:            cbNeed = sizeof( CNetSaveInfo ); break;
    // MUST be listed: CNetPlyrJoin is variable length. CmdEnumPlyrs sends m_iLen bytes
    // (sizeof + strlen( name ) + 2, from Alloc( CPlayer* )), and CmdPlyrJoin's Alloc( pData )
    // copies m_iLen bytes and the name. The size/m_iLen checks here are what stop a
    // 12-byte datagram with a forged m_iLen (unlisted types are denied by default).
    // So: the fixed fields fit, m_iLen is no less than them and no more than arrived, and
    // the name ends inside m_iLen.
    case cmd_plyr_join: {
        if ( cbAvail < (int)sizeof( CNetPlyrJoin ) ) return FALSE;
        const CNetPlyrJoin* pJoin = (const CNetPlyrJoin*)this;
        if ( pJoin->m_iLen < (int)sizeof( CNetPlyrJoin ) || pJoin->m_iLen > cbAvail ) return FALSE;
        int cbName = pJoin->m_iLen - (int)( pJoin->m_sName - (const char*)pJoin );
        if ( memchr( pJoin->m_sName, 0, cbName ) == NULL ) return FALSE;
        cbNeed = pJoin->m_iLen;
        break;
    }
    // MUST be listed, same reason: every sender posts the whole struct (OnMsgJoin's
    // CNetEnumPlyrs; SDL2PickPlayerDialog's CNetSelectPlyr, which CmdSelectPlyr turns into
    // ok/not_ok/taken and sends back at sizeof), and the handlers read m_iNetNum/m_iPlyrNum.
    case cmd_enum_plyrs:       cbNeed = sizeof( CNetEnumPlyrs ); break;
    case cmd_select_plyr:
    case cmd_select_ok:
    case cmd_select_not_ok:
    case cmd_plyr_taken:       cbNeed = sizeof( CNetSelectPlyr ); break;
    case unit_damage:          cbNeed = sizeof( CMsgUnitDamage ); break;
    case unit_set_damage:      cbNeed = sizeof( CMsgUnitSetDamage ); break;
    case destroy_unit:
    case unit_destroying:
    case stop_destroy_unit:
    case stop_unit_destroying: cbNeed = sizeof( CMsgDestroyUnit ); break;
    case delete_unit:          cbNeed = sizeof( CMsgDeleteUnit ); break;
    case attack:               cbNeed = sizeof( CMsgAttack ); break;
    case unit_attacked:        cbNeed = sizeof( CMsgUnitAttacked ); break;
    case see_unit:             cbNeed = sizeof( CMsgSeeUnit ); break;
    // MUST be listed, same reason: every other fixed-size type that ProcessMessage casts, or
    // that the AI casts (CAIMsg reads the record an ai_msg wraps), and reads past the header.
    // Every sender posts sizeof( its struct ); wire_layout_assert.cpp pins each size.
    // deploy_it has no sender.
    case cmd_plyr_status:      cbNeed = sizeof( CNetPlyrStatus ); break;
    case cmd_init_done:        cbNeed = sizeof( CNetInitDone ); break;
    case cmd_play:             cbNeed = sizeof( CNetPlay ); break;
    case cmd_to_ai:            cbNeed = sizeof( CNetToAi ); break;
    case build_bridge:
    case err_build_bridge:     cbNeed = sizeof( CMsgBuildBridge ); break;
    case bridge_new:           cbNeed = sizeof( CMsgBridgeNew ); break;
    case bridge_done:          cbNeed = sizeof( CMsgBridgeDone ); break;
    case unit_repair:
    case unit_set_repair:      cbNeed = sizeof( CMsgUnitRepair ); break;
    case deploy_it:            cbNeed = sizeof( CMsgDeployIt ); break;
    case plyr_dying:           cbNeed = sizeof( CMsgPlyrDying ); break;
    case set_rsrch:            cbNeed = sizeof( CMsgRsrch ); break;
    case repair_veh:           cbNeed = sizeof( CMsgRepairVeh ); break;
    case repair_bldg:          cbNeed = sizeof( CMsgRepairBldg ); break;
    case load_carrier:         cbNeed = sizeof( CMsgLoadCarrier ); break;
    case unload_carrier:       cbNeed = sizeof( CMsgUnloadCarrier ); break;
    case unit_control:         cbNeed = sizeof( CMsgUnitControl ); break;
    case set_relations:        cbNeed = sizeof( CMsgSetRelations ); break;
    case game_speed:           cbNeed = sizeof( CMsgGameSpeed ); break;
    case bldg_materials:       cbNeed = sizeof( CMsgBldgMat ); break;
    case give_unit:            cbNeed = sizeof( CMsgGiveUnit ); break;
    case set_time:             cbNeed = sizeof( CMsgSetTime ); break;
    case start_file:           cbNeed = sizeof( CMsgStartFile ); break;
    case cancel_load:          cbNeed = sizeof( CMsgCancelLoad ); break;
    // Header-only control messages: every sender posts a bare CNetCmd
    // (main.cpp Pause/Resume) or the memberless CMsgStartLoadedGame, and the
    // handlers read nothing past the header. Sized explicitly so the default
    // below can deny (017): an unlisted type used to fall through to
    // sizeof( CNetCmd ) and pass at 12 bytes whatever it claimed to be.
    case cmd_pause:
    case cmd_resume:           cbNeed = sizeof( CNetCmd ); break;
    case start_loaded_game:    cbNeed = sizeof( CMsgStartLoadedGame ); break;
    // No live sender (plyr_dead is local-only per its enum comment; host
    // migration via cmd_new_server was never implemented), but both structs
    // are size-pinned in wire_layout_assert.cpp, so size them at sizeof
    // rather than leaving them to the deny default.
    case plyr_dead:            cbNeed = sizeof( CMsgPlyrDead ); break;
    case cmd_new_server:       cbNeed = sizeof( CMsgNewServer ); break;
    case pause_messages:       cbNeed = sizeof( CMsgPauseMsg ); break;
    case ai_gpf_takeover:      cbNeed = sizeof( CNetAiGpf ); break;
    case research_disc:        cbNeed = sizeof( CNetRsrchDisc ); break;
    case unit_loaded:          cbNeed = sizeof( CMsgLoaded ); break;
    case unit_repaired:        cbNeed = sizeof( CMsgRepaired ); break;
    case build_civ:            cbNeed = sizeof( CMsgBuildCiv ); break;
    case scenario:             cbNeed = sizeof( CMsgScenario ); break;
    case scenario_atk:         cbNeed = sizeof( CMsgScenarioAtk ); break;
    case out_of_LOS:           cbNeed = sizeof( CMsgOutOfLos ); break;
    // MUST be listed, and m_iBufLen is checked too: CmdGetFile allocates m_iBufLen bytes and
    // receives the save into them. The host sends its save file's length (a few MB).
    case cmd_get_file: {
        if ( cbAvail < (int)sizeof( CNetGetFile ) ) return FALSE;
        int iBufLen = ( (const CNetGetFile*)this )->m_iBufLen;
        if ( iBufLen <= 0 || iBufLen > MAX_NET_GAME_FILE ) return FALSE;
        cbNeed = sizeof( CNetGetFile );
        break;
    }

    // Compound (variable-length) messages are sent at SendSize() = header +
    // m_iNumMsgs*elem, NOT the full struct. Checking against sizeof(the whole
    // struct) — which embeds the MAX element array (~VP_MAXSENDDATA) — rejected
    // EVERY real compound message (a few-vehicle veh_comp_loc is ~54 bytes vs a
    // ~kB max struct): the "type-85 too-short" drops seen live on the Win host
    // AND the Linux client at game start, and a source of client desync (dropped
    // unit-location/damage batches). Validate the declared count instead: header
    // must fit, count must be in range, then exactly count elements must fit.
    case veh_comp_loc: {
        int hdr = sizeof( CNetCmd ) + sizeof( int );
        if ( cbAvail < hdr ) return FALSE;
        int n = ( (const CMsgVehCompLoc*)this )->m_iNumMsgs;
        if ( n < 0 || n > NUM_LOC_ELEM ) return FALSE;
        cbNeed = hdr + n * (int)sizeof( CMsgVehCompLocElem );
        break;
    }
    case comp_unit_damage: {
        int hdr = sizeof( CNetCmd ) + sizeof( int );
        if ( cbAvail < hdr ) return FALSE;
        int n = ( (const CMsgCompUnitDamage*)this )->m_iNumMsgs;
        if ( n < 0 || n > NUM_UNIT_DAMAGE_ELEM ) return FALSE;
        cbNeed = hdr + n * (int)sizeof( CMsgCompUnitDamageElem );
        break;
    }
    case comp_unit_set_damage: {
        int hdr = sizeof( CNetCmd ) + sizeof( int );
        if ( cbAvail < hdr ) return FALSE;
        int n = ( (const CMsgCompUnitSetDamage*)this )->m_iNumMsgs;
        if ( n < 0 || n > NUM_UNIT_SET_DAMAGE_ELEM ) return FALSE;
        cbNeed = hdr + n * (int)sizeof( CMsgCompUnitDamageElem );
        break;
    }
    case shoot_gun: {
        // Also compound; previously fell through to the lenient default (sizeof
        // CNetCmd) so a truncated shoot could reach element indexing. Same guard.
        int hdr = sizeof( CNetCmd ) + sizeof( int );
        if ( cbAvail < hdr ) return FALSE;
        int n = ( (const CMsgShoot*)this )->m_iNumMsgs;
        if ( n < 0 || n > NUM_SHOOT_ELEM ) return FALSE;
        cbNeed = hdr + n * (int)sizeof( CMsgShootElem );
        break;
    }

    // Default-deny (017): every message type with a sender is sized above,
    // and tests/cmake/check_fitsbuffer_coverage.cmake fails the build if a
    // new enum value arrives without a rule. Anything else - an unknown or
    // garbage type byte, last_message, the dead cmd_game_data slot - is
    // rejected instead of being trusted at header size.
    default:                   return FALSE;
    }

    return cbAvail >= cbNeed;
}
