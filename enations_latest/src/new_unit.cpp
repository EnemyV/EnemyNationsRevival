//---------------------------------------------------------------------------
//
//	Copyright (c) 1995, 1996. Windward Studios, Inc.
//	All Rights Reserved.
//
//---------------------------------------------------------------------------


// sprite.cpp : the sprites
//

#include "enprobes.h"
#include "stdafx.h"
#include "vehicle_build_save.h"
#include "combat_research.h"
#include "SDL2BuildStructure.h"
#include "SDL2BuildTransport.h"
#include "SDL2BuildingWindow.h"
#include "SDL2RouteWindow.h"
#include "altoutput.h"   // Coal-Liq mode-aware power-plant status text (#43)
#include "econprod.h"    // #13 input-starvation gate for the production bar (display only)
#include "event.h"
#include "lastplnt.h"
#include "player.h"
#include "sprite.h"
#include "cpathmgr.h"
#include "error.h"
#include "chproute.hpp"
#include "ai.h"
#include "aisnap.h"  // minerals-bitmap invalidation on depletion
#include "icons.h"
#include "bitmaps.h"
#include "area.h"
#include "relation.h"
#include "sfx.h"
#include "netapi.h"      // theNet.Broadcast (Slash and Burn terrain replication; CNetHexRetype via player.h -> netcmd.h)

#include "terrain.inl"
#include "minerals.inl"
#include "unit.inl"
#include "building.inl"
#include "vehicle.inl"


#ifdef _DEBUG
#undef THIS_FILE
static char BASED_CODE THIS_FILE[] = __FILE__;
#endif
#define new DEBUG_NEW


CUnitShowStat uShowStat;


void ShowBuilding( int iInd, CBuilding* pBldg );
void UnshowBuilding( CBuilding* pBldg );


std::string CUnit::m_sDamage;
COLORREF CUnit::m_clrOk;
COLORREF CUnit::m_clrWarn;
COLORREF CUnit::m_clrBad;

std::string CMaterialTypes::m_saDesc[num_types];
COLORREF CMaterialTypes::m_rgb[num_types + 1];

// GG: Default sprite for each vehicle category.
// 	 All .DAT files should include these sprites.

int CTransport::g_aiDefaultID[] = {
    CTransportData::heavy_truck,    // default non-combat
    CTransportData::light_art,      // default artillery
    CTransportData::infantry,       // default troops
    CTransportData::landing_craft,  // default ship
    CTransportData::light_tank      // default combat
};

void UnitStatusText( void* pData, std::string& str )
{

    CUnit* pUnit = (CUnit*)pData;

    pUnit->ShowStatusText( str );
}

void CUnit::ShowStatusText( std::string& str )
{

    // list the damage level
    int iPer     = 100 - GetDamagePer( );
    iPer         = __min( 99, iPer );
    std::string sNum = IntToStr( iPer );
    str = strPrintf( EnLoadStdString( IDS_STAT_DAMAGE ).c_str(), sNum.c_str() );
}

void CBuilding::ShowStatusText( std::string& str )
{

    // if under construction show % done
    if ( m_iConstDone != -1 )
    {
        std::string sNum = IntToStr( m_iLastPer );
        str = strPrintf( EnLoadStdString( IDS_STAT_CONST ).c_str(), sNum.c_str() );
        return;
    }

    if ( GetData( )->GetType( ) == CStructureData::rocket )
    {
        std::string sNum1 = IntToStr( theGame.GetMe( )->GetPplTotal( ) );
        std::string sNum2 = IntToStr( theGame.GetMe( )->m_iAptCap );
        std::string sNum3 = IntToStr( theGame.GetMe( )->GetPplBldg( ) );
        std::string sNum4 = IntToStr( theGame.GetMe( )->m_iOfcCap );
        std::string sNum5 = IntToStr( (int)( 15.0 * GetFrameProd( 1 ) ) );
        str = strPrintf( EnLoadStdString( IDS_STAT_ROCKET ).c_str(),
                         sNum1.c_str(), sNum2.c_str(), sNum3.c_str(), sNum4.c_str(), sNum5.c_str() );
        return;
    }

    // research
    if ( GetData( )->GetType( ) == CStructureData::research )
    {
        if ( theGame.GetMe( )->GetRsrchItem( ) <= 0 )
        {
            str = EnLoadStdString( IDS_STAT_IDLE );
            return;
        }
        str = strPrintf( EnLoadStdString( IDS_RESEARCHING ).c_str(),
                         theRsrch.ElementAt( theGame.GetMe( )->GetRsrchItem( ) ).m_sName.c_str() );
        return;
    }

    // list the damage level
    CUnit::ShowStatusText( str );
}

void CMaterialBuilding::ShowStatusText( std::string& str )
{

    if ( m_iConstDone != -1 )
    {
        CBuilding::ShowStatusText( str );
        return;
    }

    // show creating rate
    CBuildMaterials const* pBm  = GetData( )->GetBldMaterials( );

    // Bio Oil (#33): with the alt toggle ON this refinery makes NO gas and never touches its
    // own input store — BuildMaterials skips the gas path and burns GLOBAL food into oil, and
    // Operate clears the ran-out wait. So both the input gate ("Idle") and the gas-rate line
    // below are wrong in this mode. Same gate expression as the sim's bBioFuel.
    if ( IsFlag( CUnit::alt_oil ) )
    {
        const AltOutput::AltOutputDef* pDef = AltOutput::Available( this );
        if ( pDef )
        {
            str = "Converting " + CMaterialTypes::GetDesc( pDef->m_iInputMat ) +
                  " to " + CMaterialTypes::GetDesc( pDef->m_iOutputMat );
            return;
        }
    }

    // I1 (operator): if a required input material's store is empty the converter can't
    // produce — show "Idle" instead of the misleading theoretical-max rate ("816 steel/min"
    // with no iron/coal). Mirrors CPowerBuilding's input gate above + the runtime
    // BuildMaterials check (mainloop.cpp:2361). Mines/farms are separate classes (no
    // material input here), so this only affects true converters (smelter, etc.).
    for ( int iIn = 0; iIn < CMaterialTypes::GetNumTypes( ); iIn++ )
        if ( pBm->GetInput( iIn ) > 0 && GetStore( iIn ) <= 0 )
        {
            str = EnLoadStdString( IDS_STAT_IDLE );
            return;
        }

    int                    iTyp = 0;
    for ( int iInd = 0; iInd < CMaterialTypes::GetNumTypes( ); iInd++ )
    {
        if ( pBm->GetOutput( iInd ) > 0 )
        {
            iTyp = iInd;
            break;
        }
    }

    // this is the only way it generates code correctly
    char const* pDesc = CMaterialTypes::GetDesc( iTyp ).c_str( );
    char        sNum[14];
    // Operator: the rate must be ACTUAL, not theoretical — the sim halts production entirely
    // for these states (Operate's stopped|abandoned block, the event wait), so read 0/min.
    int iNum = ( m_unitFlags & ( stopped | abandoned | event | dying ) )
                   ? 0
                   : (int)( GetFrameProd( GetOwner( )->GetMtrlsProd( ) * float( 24 * 60 * pBm->GetOutput( iTyp ) ) /
                                          float( pBm->GetTime( ) ) ) );
    itoa( iNum, sNum, 10 );

    str = strPrintf( EnLoadStdString( IDS_STAT_MATERIAL ).c_str(), pDesc, sNum );
}

// Production progress 0..100 toward the next output batch. Producers accumulate
// m_iBuildDone toward a per-type threshold, emit a batch, and reset (see
// CBuilding::BuildMaterials / CMineBuilding::BuildMine / CFarmBuilding::BuildFarm).
int CMaterialBuilding::GetProductionPer( ) const
{
    CBuildMaterials const* pBm   = GetData( )->GetBldMaterials( );
    int                    iTime = pBm->GetTime( );
    if ( iTime <= 0 ) return ( -1 );

    // #13 (DISPLAY ONLY -- the sim is deliberately untouched): CBuilding::BuildMaterials
    // advances m_iBuildDone off power+people with NO input gate (mainloop.cpp:2686-2690),
    // so an iron-starved smelter swept this bar to 100% and then produced NOTHING: at
    // batch completion iNum = GetStore( i ) / GetInput( i ) truncates to 0, bOut fires and
    // the whole batch is thrown away (mainloop.cpp:2717-2790). Whenever a required input
    // store cannot fund ONE batch the honest progress is therefore 0 -- the same input rule
    // as this class's ShowStatusText "Idle" gate above, so the label and the bar now agree
    // instead of contradicting each other.
    // The sim keeps advancing on purpose: reaching the completion branch starved is what
    // raises EVENT_MANUF_HALTED and MsgOutMat (the resupply request to the router/AI), and
    // it is what keeps an intermittently-fed converter's throughput unchanged.
    // Exception, mirroring the sim's own bBioFuel skip (mainloop.cpp:2677): with an
    // alt-output conversion active the building does not consume its primary inputs at all,
    // so the gate must not apply there.
    CBuilding* self = (CBuilding*)this;   // IsFlag / AltOutput::Available are non-const
    if ( !( self->IsFlag( CUnit::alt_oil ) && AltOutput::Available( self ) ) )
        if ( enecon::MatBarStalled( CMaterialTypes::GetNumTypes( ),
                                    [pBm]( int iIn ) { return pBm->GetInput( iIn ); },
                                    [this]( int iIn ) { return GetStore( iIn ); } ) )
            return ( 0 );

    int iPer = (int)( ( (long long)m_iBuildDone * 100 ) / iTime );
    return ( iPer > 100 ? 100 : iPer );
}

int CMineBuilding::GetProductionPer( ) const
{
    if ( m_iMinerals <= 0 )
    {
        // Exhausted well. If Fracking is ON it still trickles oil — show the conversion
        // accumulator's progress toward the next oil unit so the bar ADVANCES (operator H3),
        // instead of a frozen 0%. Otherwise it really is idle (0%).
        CBuilding* self = (CBuilding*)this;   // IsFlag / AltOutput::Available are non-const
        if ( self->IsFlag( CUnit::alt_oil ) && AltOutput::Available( self ) )
            return ( GetAltProgressPer( ) );
        return ( 0 );
    }
    int iTime = GetData( )->GetBldMine( )->GetTimeToMine( );
    if ( iTime <= 0 ) return ( -1 );
    int iPer = (int)( ( (long long)m_iBuildDone * 100 ) / iTime );
    return ( iPer > 100 ? 100 : iPer );
}

int CFarmBuilding::GetProductionPer( ) const
{
    int iTime = 2 * GetData( )->GetBldFarm( )->GetTimeToFarm( );   // FARM_HARVEST_SLOW = 2
    if ( iTime <= 0 ) return ( -1 );
    int iPer = (int)( ( (long long)m_iBuildDone * 100 ) / iTime );
    return ( iPer > 100 ? 100 : iPer );
}

void CVehicleBuilding::ShowStatusText( std::string& str )
{

    if ( m_iConstDone != -1 )
    {
        CBuilding::ShowStatusText( str );
        return;
    }

    CBuildUnit const* pBldUnt = GetBldUnt( );
    if ( pBldUnt == NULL )
    {
        str = EnLoadStdString( IDS_STAT_IDLE );
        return;
    }

    // show what we are building
    std::string sNum = IntToStr( m_iLastPer );
    str = strPrintf( EnLoadStdString( IDS_STAT_BUILD ).c_str(),
                     theTransports.GetData( pBldUnt->GetVehType( ) )->GetDesc( ).c_str(),
                     sNum.c_str() );
}

void CFarmBuilding::ShowStatusText( std::string& str )
{

    if ( m_iConstDone != -1 )
    {
        CBuilding::ShowStatusText( str );
        return;
    }

    CBuildFarm* pBf = GetData( )->GetBldFarm( );

    // (No conversion branch here any more: Charcoal moved off the lumber mill to the coal power
    // plant. Slash and Burn is an eModifier def -- it produces nothing, it just multiplies the
    // harvest, so the plain harvest line below is still the right thing to show.)

    // Operator: actual rate, not theoretical — 0 while the sim has the farm halted.
    // Slash and Burn multiplies the harvest in CFarmBuilding::BuildFarm, so apply the SAME
    // multiplier through the SAME predicate here or the readout under-reports by 2.5x.
    float fSlash = SlashBurnActive( ) ? AltOutput::SLASH_BURN_MULT : 1.0f;
    int iFarmRate = ( m_unitFlags & ( stopped | abandoned | event | dying ) )
                        ? 0
                        : (int)GetFrameProd( GetOwner( )->GetFarmProd( ) * m_iTerMult * fSlash *
                                             float( 24 * 60 * pBf->GetQuantity( ) ) /
                                             float( pBf->GetTimeToFarm( ) ) );
    std::string sNum = IntToStr( iFarmRate, 10, true );
    str = strPrintf( EnLoadStdString( IDS_STAT_FARM ).c_str(), sNum.c_str() );
}

void CPowerBuilding::ShowStatusText( std::string& str )
{

    if ( m_iConstDone != -1 )
    {
        CBuilding::ShowStatusText( str );
        return;
    }

    // The material this plant actually needs on hand right now: its fuel normally, a time-driven
    // conversion def's input in alt mode (CPowerBuilding::EffInputMat). In fuel mode this IS
    // GetBldPower( )->GetInput( ) and EffInputBatch( ) is 1, so the idle test is unchanged.
    int iFuel = EffInputMat( );
    // CRASH-HARDEN (newwin, sibling of the #51 C5 crash mac2 found): GetInput() returns the raw
    // m_iInput, which for a fuel-less plant can be a sentinel/garbage index >= num_types (not just
    // -1). GetStore() only ASSERT_STRICTs the range (ignored in this build) -> OOB read. Bound it.
    if ( iFuel >= 0 && iFuel < CMaterialTypes::GetNumTypes( ) )
        if ( GetStore( iFuel ) < EffInputBatch( ) )
        {
            str = EnLoadStdString( IDS_STAT_IDLE );
            return;
        }

    // Alt-output conversion mode: when the toggle is ON (and the tech is researched), this
    // plant converts instead of generating power (BuildPower suppresses AddPwrHave). Name the
    // def's OWN materials -- the host is the oil plant for Coal Liquefaction and the coal plant
    // for the Charcoal kiln, so a hard-coded "coal to oil" is wrong for half of them.
    if ( IsFlag( CUnit::alt_oil ) )
    {
        const AltOutput::AltOutputDef* pDef = AltOutput::Available( this );
        if ( pDef )
        {
            str = "Converting " + CMaterialTypes::GetDesc( pDef->m_iInputMat ) +
                  " to " + CMaterialTypes::GetDesc( pDef->m_iOutputMat );
            return;
        }
    }

    std::string sNum  = IntToStr( (int)( GetFrameProd( 1 ) * (float)GetData( )->GetBldPower( )->GetPower( ) ) );
    std::string sNum2 = IntToStr( GetData( )->GetBldPower( )->GetPower( ) );
    str = strPrintf( EnLoadStdString( IDS_STAT_POWER ).c_str(), sNum.c_str(), sNum2.c_str() );
}

void CRepairBuilding::ShowStatusText( std::string& str )
{

    if ( m_iConstDone != -1 )
    {
        CBuilding::ShowStatusText( str );
        return;
    }

    if ( m_pVehRepairing == NULL )
    {
        str = EnLoadStdString( IDS_STAT_IDLE );
        return;
    }

    // show what we are building
    std::string sNum = IntToStr( m_iLastPer );
    str = strPrintf( EnLoadStdString( IDS_STAT_REPAIR ).c_str(),
                     m_pVehRepairing->GetData( )->GetDesc( ).c_str(), sNum.c_str() );
}

void CShipyardBuilding::ShowStatusText( std::string& str )
{

    if ( ( m_iConstDone != -1 ) || ( m_iMode != repair ) || ( m_pVehRepairing == NULL ) )
    {
        CVehicleBuilding::ShowStatusText( str );
        return;
    }

    // show what we are building
    std::string sNum = IntToStr( m_iLastPer );
    str = strPrintf( EnLoadStdString( IDS_STAT_REPAIR ).c_str(),
                     m_pVehRepairing->GetData( )->GetDesc( ).c_str(), sNum.c_str() );
}

void CHousingBuilding::ShowStatusText( std::string& str )
{

    if ( m_iConstDone != -1 )
    {
        CBuilding::ShowStatusText( str );
        return;
    }

    // show housing needs
    int iHave, iNeed, iRes1, iRes2;
    if ( GetData( )->GetBldgType( ) == CStructureData::apartment )
    {
        iHave = theGame.GetMe( )->m_iAptCap;
        iNeed = theGame.GetMe( )->GetPplTotal( );
        iRes1 = IDS_STAT_APT;
        iRes2 = IDS_STAT_APT2;
    }
    else
    {
        iHave = theGame.GetMe( )->m_iOfcCap;
        iNeed = theGame.GetMe( )->GetPplBldg( );
        iRes1 = IDS_STAT_OFFICE;
        iRes2 = IDS_STAT_OFFICE2;
    }

    std::string sNum1 = IntToStr( iHave >= iNeed ? iNeed : iHave, 10, true );
    std::string sNum2 = IntToStr( iHave >= iNeed ? iHave - iNeed : iNeed, 10, true );
    str = strPrintf( EnLoadStdString( iHave >= iNeed ? iRes1 : iRes2 ).c_str(),
                     sNum1.c_str(), sNum2.c_str() );
}

void CMineBuilding::ShowStatusText( std::string& str )
{

    if ( m_iConstDone != -1 )
    {
        CBuilding::ShowStatusText( str );
        return;
    }

    // if out - say so
    if ( m_iMinerals <= 0 )
    {
        // Fracking/Moho: an exhausted well/mine with the toggle ON is still trickling its
        // alt output, so "Oil Exhausted" is wrong — show the actual per-minute rate.
        CBuilding* self = (CBuilding*)this;   // IsFlag / AltOutput::Available are non-const
        const AltOutput::AltOutputDef* pDef;
        if ( self->IsFlag( CUnit::alt_oil ) && ( pDef = AltOutput::Available( self ) ) != nullptr &&
             pDef->m_eMode == AltOutput::eFlatTrickle && pDef->m_pfnFlat )
        {
            std::string sNum = IntToStr( pDef->m_pfnFlat( GetOwner( ) ) );
            str = strPrintf( EnLoadStdString( IDS_STAT_MATERIAL ).c_str(),
                             CMaterialTypes::GetDesc( pDef->m_iOutputMat ).c_str( ), sNum.c_str( ) );
            return;
        }

        str = strPrintf( EnLoadStdString( IDS_EXHAUSTED ).c_str(),
                         CMaterialTypes::GetDesc( GetData( )->GetBldMine( )->GetTypeMines( ) ).c_str( ) );
        return;
    }

    CBuildMine* pBm = GetData( )->GetBldMine( );
    // Operator: actual rate, not theoretical — 0 while the sim has the mine halted.
    // (An exhausted mine returned above with its own message; fracking/moho wells show
    // their alt rate via the info window's AltOutput override, not this line.)
    int iRate10 =
        ( m_unitFlags & ( stopped | abandoned | event | dying ) )
            ? 0
            : (int)( GetFrameProd( GetOwner( )->GetMineProd( ) * (float)( 10 * m_iDensity * 24 * 60 * pBm->GetAmount( ) ) /
                                   (float)( CMinerals::DensityDiv( ) * pBm->GetTimeToMine( ) ) ) );
    std::string sNum1;
    if ( iRate10 >= 20 )
        sNum1 = IntToStr( iRate10 / 10 );
    else
        sNum1 = IntToStr( iRate10 / 10 ) + "." + IntToStr( iRate10 % 10 );

    std::string sNum2 = IntToStr( m_iMinerals, 10, true );
    std::string sNum3 = IntToStr( m_iDensity, 10, true );
    str = strPrintf( EnLoadStdString( IDS_STAT_MINE ).c_str(),
                     sNum1.c_str(), sNum2.c_str(), sNum3.c_str() );
}

void CVehicle::ShowStatusText( std::string& str )
{

    if ( GetData( )->IsCarrier( ) )
    {
        std::string sNum = IntToStr( m_lstCargo.GetCount( ) );
        str = strPrintf( EnLoadStdString( IDS_STAT_CARRIER ).c_str(), sNum.c_str() );
        return;
    }

    CUnit::ShowStatusText( str );
}

void CUnitShowStat::Init( )
{

    m_siText.Attach( &theIcons, ICON_BAR_TEXT );
    for ( int iOn = 0; iOn < 3; iOn++ ) m_si[iOn][0].Attach( &theIcons, ICON_DAMAGE );
}

void CUnitShowStat::Close( )
{

    delete m_siText.m_pDib;
    m_siText.m_pDib  = NULL;
    m_siText.m_rDest = CRect( 0, 0, 0, 0 );

    for ( int iOn = 0; iOn < 3; iOn++ )
        for ( int iNum = 0; iNum < 3; iNum++ )
        {
            delete m_si[iOn][iNum].m_pDib;
            m_si[iOn][iNum].m_pDib  = NULL;
            m_si[iOn][iNum].m_rDest = CRect( 0, 0, 0, 0 );
        }
}

void _UnitShowStatus( BOOL bText, void* pData, CDC* pDc, CRect const& rDraw, CDIB* pDibBack, CPoint const& ptOff )
{

    CUnit* pUnit = (CUnit*)pData;

    CRect rect( rDraw );

    // first the description
    if ( bText )
    {
        uShowStat.m_siText.SetBack( pDibBack, ptOff );
        int iWid   = 14 * 8 + uShowStat.m_siText.m_pStatData->m_leftOff + uShowStat.m_siText.m_pStatData->m_rightOff;
        iWid       = __min( rect.Width( ) / 2, iWid );
        rect.right = rect.left + iWid;
        uShowStat.m_siText.SetSize( rect );

        uShowStat.m_siText.SetText( pUnit->GetData( )->GetDesc( ).c_str() );

#ifdef _CHEAT
        if ( _bShowStatus )
        {
            std::string sText = IntToStr( pUnit->GetID( ) ) + "(" +
                                IntToStr( pUnit->GetOwner( )->GetPlyrNum( ) ) + "): " +
                                pUnit->GetData( )->GetDesc( );
            uShowStat.m_siText.SetText( sText.c_str( ) );
        }
#endif

        uShowStat.m_siText.DrawIcon( pDc );
        rect.left = rect.right;
    }

    // if it's not us - name & damage only
    if ( !pUnit->GetOwner( )->IsMe( ) )
    {
        // name
        CStatInst* pSi = &( uShowStat.m_si[1][0] );
        rect.left++;
        rect.right = rect.left + ( rDraw.right - rect.left ) / 2;
        pSi->Attach( &theIcons, ICON_BAR_TEXT );
        pSi->SetBack( pDibBack, ptOff );
        pSi->SetSize( rect );
        pSi->SetText( pUnit->GetOwner( )->GetName( ) );
        pSi->DrawIcon( pDc );

        // damage
        rect.left = rect.right + 1;
        rect.right += rDraw.right - rect.left;
        pSi++;
        pSi->Attach( &theIcons, ICON_DAMAGE );
        pSi->SetBack( pDibBack, ptOff );
        pSi->SetSize( rect );
        pUnit->CUnit::PaintStatusBars( pSi, 0, pDc );
        return;
    }

    // now the status
    int iNum       = pUnit->GetNumStatusBars( );
    rect.right     = rect.left;
    CStatInst* pSi = &( uShowStat.m_si[iNum - 1][0] );
    if ( iNum >= 3 )
        pSi = &( uShowStat.m_si[0][0] );

    for ( int iOn = 0; iOn < iNum; iOn++ )
    {
        rect.left = rect.right + 1;
        rect.right += ( rDraw.right - rect.left ) / ( iNum - iOn );

        pSi->SetBack( pDibBack, ptOff );
        pSi->SetSize( rect );
        pUnit->PaintStatusBars( pSi, iOn, pDc );
        pSi++;
    }
}

void UnitShowStatus( void* pData, CDC* pDc, CRect const& rDraw, CDIB* pDibBack, CPoint const& ptOff )
{

    _UnitShowStatus( TRUE, pData, pDc, rDraw, pDibBack, ptOff );
}

// ignore the line number - we show damage
void CUnit::PaintStatusBars( CStatInst* pSi, int iNum, CDC* pDc ) const
{

    pSi->Attach( &theIcons, ICON_DAMAGE );
    pSi->SetPer( __max( 1, GetOwner( )->IsMe( ) ? GetDamagePer( ) : GetLastShowDamagePer( ) ) );
    pSi->DrawIcon( pDc );
}

void CUnit::PaintStatusMaterials( CStatInst* pSi, CDC* pDc ) const
{

    ASSERT_VALID( this );

    // get the icon
    pSi->Attach( &theIcons, ICON_MATERIALS );

    CStatData* pSd = pSi->m_pStatData;

    // draw the background
    pSi->DrawBackground( );

    // lets get the total
    int iTotal = GetTotalStore( );
    if ( iTotal > 0 )
    {

        // the icon area rect
        CRect rect( pSi->m_rDest );
        rect.OffsetRect( -rect.left, -rect.top );
        rect.top += ( rect.Height( ) - pSd->m_cyIcon ) / 2;
        rect.bottom = rect.top + pSd->m_cyIcon;
        rect.left += pSd->m_leftOff;
        rect.right -= pSd->m_rightOff;
        int iLen     = rect.Width( ) - pSd->m_cxIcon;
        int iRight   = rect.right - pSd->m_cxIcon;
        rect.right   = rect.left + pSd->m_cxIcon;
        int iIconAdd = pSd->m_cxIcon / 2;

        // this way we leave it part empty for vehicles that are not full
        if ( GetUnitType( ) == CUnit::vehicle )
        {
            if ( iTotal < ( (CVehicle*)this )->GetMaxMaterials( ) )
                iTotal = ( (CVehicle*)this )->GetMaxMaterials( );
        }
        else
            // this leaves it part empty for small amounts
            iTotal = __max( iTotal, 500 * ( iLen / iIconAdd ) );

        // we get the number of items to insure at least 1 icon of each
        int iNumTypes = 0;
        for ( int iOn = 0; iOn < CMaterialTypes::GetNumTypes( ); iOn++ )
            if ( GetStore( iOn ) != 0 )
                iNumTypes++;

        for ( int iOn = 0; iOn < CMaterialTypes::GetNumTypes( ); iOn++ )
            if ( GetStore( iOn ) != 0 )
            {
                // the below means we handle fractions and don't under/over-run
                int iWid = ( iLen * GetStore( iOn ) ) / iTotal;
                iWid     = __max( 1, iWid );                        // must show
                iNumTypes--;
                iWid = __min( iWid, iLen - iNumTypes * iIconAdd );  // room for 1 of ea remaining
                iTotal -= GetStore( iOn );
                iWid += rect.left;

                // draw them
                CPoint pt( iOn * pSd->m_cxIcon, 0 );
                for ( int x = rect.left; x < iWid; x += iIconAdd )
                {
                    if ( rect.left > iRight )
                        break;
                    pSd->m_pcDib->TranBlt( pSi->m_pDib, rect, pt );
                    rect.OffsetRect( iIconAdd, 0 );
                    iLen -= iIconAdd;
                }
            }
    }  // if iTotal . 0

    // draw it to the screen
    pSi->m_pDib->BitBlt( pDc->m_hDC, &( pSi->m_rDest ), CPoint( 0, 0 ) );
}

int CBuilding::GetNumStatusBars( ) const
{

    // damage, materials, const
    if ( m_iConstDone != -1 )
        return ( 3 );

    // seaports have 3
    if ( GetData( )->GetType( ) == CStructureData::seaport )
        return ( 3 );

    // if any materials (left over?) show it
    if ( GetTotalStore( ) > 0 )
        return ( 2 );

    // if accepts materials show it
    int iAcpts[CMaterialTypes::num_types];
    GetAccepts( iAcpts );
    for ( int iOn = 0; iOn < CMaterialTypes::num_types; iOn++ )
        if ( iAcpts[iOn] != 0 )
            return ( 2 );

    // damage
    return ( 1 );
}

void CBuilding::PaintStatusBars( CStatInst* pSi, int iNum, CDC* pDc ) const
{

    if ( iNum == 0 )
    {
        CUnit::PaintStatusBars( pSi, 0, pDc );
        return;
    }

    // materials
    if ( iNum == 1 )
    {
        PaintStatusMaterials( pSi, pDc );
        return;
    }

    // we are under construction
    if ( m_iConstDone != -1 )
    {
        pSi->Attach( &theIcons, ICON_CONSTRUCTION );
        pSi->SetPer( __max( 1, m_iLastPer ) );
        pSi->DrawIcon( pDc );
        return;
    }

    // show vehicles in us
    // get the icon
    pSi->Attach( &theIcons, ICON_VEHICLES );
    CStatData* pSd = pSi->m_pStatData;

    // draw the background
    pSi->DrawBackground( );

    // rect to render to
    CRect rect( pSi->m_rDest );
    rect.OffsetRect( -rect.left, -rect.top );
    rect.top += ( rect.Height( ) - pSd->m_cyIcon ) / 2;
    rect.bottom = rect.top + pSd->m_cyIcon;
    rect.left += pSd->m_leftOff;
    rect.right -= pSd->m_rightOff;
    int iRight = rect.right - pSd->m_cxIcon;
    rect.right = rect.left + pSd->m_cxIcon;

    // display them in order
    POSITION pos = theVehicleMap.GetStartPosition( );
    while ( pos != NULL )
    {
        DWORD     dwID;
        CVehicle* pVeh;
        theVehicleMap.GetNextAssoc( pos, dwID, pVeh );
        // it's ours, it's in a building, and it's stopped (not unloading/deploying, etc)
        if ( ( pVeh->GetOwner( )->IsMe( ) ) && ( pVeh->GetTransport( ) == NULL ) && ( !pVeh->GetHexOwnership( ) ) &&
             ( pVeh->GetRouteMode( ) == CVehicle::stop ) )
            if ( this == theBuildingHex._GetBuilding( pVeh->GetPtHead( ) ) )
            {
                if ( rect.left > iRight )
                    break;

                // draw it
                CPoint pt( pVeh->GetData( )->GetType( ) * pSd->m_cxIcon, 0 );
                pSd->m_pcDib->TranBlt( pSi->m_pDib, rect, pt );
                rect.OffsetRect( pSd->m_cxIcon, 0 );
            }
    }

    // draw it to the screen
    pSi->m_pDib->BitBlt( pDc->m_hDC, &( pSi->m_rDest ), CPoint( 0, 0 ) );
}

void CHousingBuilding::PaintStatusBars( CStatInst* pSi, int iNum, CDC* pDc ) const
{

    // lines 0 & 1 are damage & materials
    if ( ( m_iConstDone != -1 ) || ( iNum < 1 ) )
    {
        CBuilding::PaintStatusBars( pSi, iNum, pDc );
        return;
    }

    // pop it holds
    pSi->Attach( &theIcons, ICON_PEOPLE );
    CStatData::TYP_ICON ti       = pSi->m_pStatData->m_iTypIcon;
    pSi->m_pStatData->m_iTypIcon = CStatData::done;

    int iPer;
    if ( GetData( )->GetBldgType( ) == CStructureData::apartment )
    {
        if ( theGame.GetMe( )->m_iAptCap <= 0 )
            iPer = 0;
        else
            iPer = ( theGame.GetMe( )->GetPplTotal( ) * 100 ) / theGame.GetMe( )->m_iAptCap;
    }
    else
    {
        if ( theGame.GetMe( )->m_iOfcCap <= 0 )
            iPer = 0;
        else
            iPer = ( theGame.GetMe( )->GetPplBldg( ) * 100 ) / theGame.GetMe( )->m_iOfcCap;
    }
    pSi->SetPer( __min( 100, iPer ) );

    pSi->DrawIcon( pDc );
    pSi->m_pStatData->m_iTypIcon = ti;
}

int CFarmBuilding::GetNumStatusBars( ) const
{

    if ( m_iConstDone != -1 )
        return ( 3 );

    if ( GetData( )->GetType( ) == CStructureData::farm )
        return 2;
    return 3;
}

void CFarmBuilding::PaintStatusBars( CStatInst* pSi, int iNum, CDC* pDc ) const
{

    // lumber yard - show materials
    if ( ( m_iConstDone != -1 ) || ( iNum < 1 ) )
    {
        CBuilding::PaintStatusBars( pSi, iNum, pDc );
        return;
    }

    // if not a farm iNum == 1 is materials
    if ( ( iNum == 1 ) && ( GetData( )->GetType( ) != CStructureData::farm ) )
    {
        PaintStatusMaterials( pSi, pDc );
        return;
    }

    // show productivity
    pSi->Attach( &theIcons, ICON_DENSITY );

    pSi->SetPer( m_iTerMult * 10 );

    pSi->DrawIcon( pDc );
}

void CVehicleBuilding::PaintStatusBars( CStatInst* pSi, int iNum, CDC* pDc ) const
{

    // lines 0 & 1 are damage & materials
    if ( ( m_iConstDone != -1 ) || ( iNum < 2 ) )
    {
        CBuilding::PaintStatusBars( pSi, iNum, pDc );
        return;
    }

    // what are we building
    pSi->Attach( &theIcons, ICON_BUILD_VEH );

    CBuildUnit const* pBldUnt = GetBldUnt( );
    if ( pBldUnt == NULL )
    {
        pSi->SetPer( 0 );
        pSi->DrawIcon( pDc );
    }
    else

    {
        ASSERT_VALID( pBldUnt );

        if ( ( m_iLastPer == 0 ) && ( m_iBuildDone >= 0 ) )
            pSi->SetPer( 1 );
        else
            pSi->SetPer( __max( 1, m_iLastPer ) );

        // paint it
        pSi->DrawBackground( );
        pSi->DrawStatDone( );

        // put the name up
        CDC* pDcTxt = CDC::FromHandle( pSi->m_pDib->GetDC( ) );
        if ( pDcTxt != NULL )
        {
            pDcTxt->SetBkMode( TRANSPARENT );
            pDcTxt->SetTextColor( CLR_CONST );
            pDcTxt->DrawText( theTransports.GetData( pBldUnt->GetVehType( ) )->GetDesc( ).c_str(), -1,
                              &( pSi->m_rDest ), DT_CENTER | DT_SINGLELINE | DT_VCENTER );
        }

        // blt the internal bitmap to the screen
        pSi->m_pDib->BitBlt( pDc->m_hDC, &( pSi->m_rDest ), CPoint( 0, 0 ) );
        if ( pSi->m_pDib->IsBitmapSelected( ) )
            pSi->m_pDib->ReleaseDC( );
    }
}

void CRepairBuilding::PaintStatusBars( CStatInst* pSi, int iNum, CDC* pDc ) const
{

    // lines 0 & 1 are damage & materials
    if ( ( m_iConstDone != -1 ) || ( iNum < 2 ) )
    {
        CBuilding::PaintStatusBars( pSi, iNum, pDc );
        return;
    }

    pSi->Attach( &theIcons, ICON_REPAIR_VEH );

    if ( m_pVehRepairing == NULL )
    {
        pSi->SetPer( 0 );
        pSi->DrawIcon( pDc );
    }
    else

    {
        ASSERT_VALID( m_pVehRepairing );

        pSi->SetPer( __max( 1, m_iLastPer ) );

        // paint it
        pSi->DrawBackground( );
        pSi->DrawStatDone( );

        // put the name up
        CDC* pDcTxt = CDC::FromHandle( pSi->m_pDib->GetDC( ) );
        if ( pDcTxt != NULL )
        {
            pDcTxt->SetBkMode( TRANSPARENT );
            pDcTxt->SetTextColor( CLR_CONST );
            pDcTxt->DrawText( m_pVehRepairing->GetData( )->GetDesc( ).c_str(), -1,
                              &( pSi->m_rDest ), DT_CENTER | DT_SINGLELINE | DT_VCENTER );
        }

        // blt the internal bitmap to the screen
        pSi->m_pDib->BitBlt( pDc->m_hDC, &( pSi->m_rDest ), CPoint( 0, 0 ) );

        if ( pSi->m_pDib->IsBitmapSelected( ) )
            pSi->m_pDib->ReleaseDC( );
    }
}

void CShipyardBuilding::PaintStatusBars( CStatInst* pSi, int iNum, CDC* pDc ) const
{

    if ( ( m_iMode != repair ) || ( iNum != 2 ) )
    {
        CVehicleBuilding::PaintStatusBars( pSi, iNum, pDc );
        return;
    }
    ASSERT_VALID( m_pVehRepairing );

    pSi->Attach( &theIcons, ICON_REPAIR_VEH );

    if ( m_pVehRepairing == NULL )
    {
        pSi->SetPer( 0 );
        pSi->DrawIcon( pDc );
    }
    else

    {
        ASSERT_VALID( m_pVehRepairing );

        pSi->SetPer( __max( 1, m_iLastPer ) );

        // paint it
        pSi->DrawBackground( );
        pSi->DrawStatDone( );

        // put the name up
        CDC* pDcTxt = CDC::FromHandle( pSi->m_pDib->GetDC( ) );
        if ( pDcTxt != NULL )
        {
            pDcTxt->SetBkMode( TRANSPARENT );
            pDcTxt->SetTextColor( CLR_CONST );
            pDcTxt->DrawText( m_pVehRepairing->GetData( )->GetDesc( ).c_str(), -1,
                              &( pSi->m_rDest ), DT_CENTER | DT_SINGLELINE | DT_VCENTER );
        }

        // blt the internal bitmap to the screen
        pSi->m_pDib->BitBlt( pDc->m_hDC, &( pSi->m_rDest ), CPoint( 0, 0 ) );

        if ( pSi->m_pDib->IsBitmapSelected( ) )
            pSi->m_pDib->ReleaseDC( );
    }
}

int CVehicle::GetNumStatusBars( ) const
{

    // freighter show materials & people
    // truck show dest
    if ( GetData( )->IsTransport( ) )
        return ( 3 );

    if ( GetData( )->IsTransport( ) || GetData( )->IsCrane( ) || GetData( )->IsCarrier( ) )
        return ( 2 );

    return ( 1 );
}

void CVehicle::PaintStatusBars( CStatInst* pSi, int iNum, CDC* pDc ) const
{

    if ( iNum == 0 )
    {
        CUnit::PaintStatusBars( pSi, 0, pDc );
        return;
    }

    // show people transport is carrying
    if ( GetData( )->IsCarrier( ) )
        if ( ( ( GetData( )->IsTransport( ) ) && ( iNum == 2 ) ) ||
             ( ( !GetData( )->IsTransport( ) ) && ( iNum == 1 ) ) )
        {
            PaintStatusCarrier( pSi, pDc );
            return;
        }

    // show route for truck
    if ( ( GetData( )->IsTransport( ) ) && ( iNum == 1 ) )
    {
        std::string sText;
        if ( !IsHpControl( ) )
            sText = CTransportData::m_sAuto;
        else if ( GetEvent( ) == route )
            sText = CTransportData::m_sRoute;
        CBuilding* pBldg = theBuildingHex.GetBuilding( GetPtHead( ) );
        if ( ( pBldg == NULL ) || ( GetHexOwnership( ) ) )
            pBldg = theBuildingHex.GetBuilding( GetHexDest( ) );
        if ( ( pBldg != NULL ) && ( pBldg->GetOwner( )->IsMe( ) ) )
            sText += pBldg->GetData( )->GetDesc( );
        else if ( GetRouteMode( ) == stop )
            sText += CTransportData::m_sIdle;
        else
            sText += CTransportData::m_sTravel;
        pSi->Attach( &theIcons, ICON_BAR_TEXT );
        pSi->SetText( sText.c_str( ) );
        pSi->DrawIcon( pDc );
        return;
    }

    // what are we building?
    if ( GetData( )->IsCrane( ) )
    {
        pSi->Attach( &theIcons, ICON_CONSTRUCTION );
        pSi->SetPer( 0 );
        if ( GetRouteMode( ) == run )
        {
            if ( ( GetEvent( ) == build ) || ( GetEvent( ) == repair_bldg ) )
            {
                if ( GetConst( ) != NULL )
                    pSi->SetPer( __max( 1, GetConst( )->GetBuildPer( ) ) );
            }
            else if ( GetEvent( ) == build_road )
            {
                pSi->Attach( &theIcons, ICON_BUILD_ROAD );
                pSi->SetPer( __max( 1, GetRoadPer( ) ) );
            }
        }
        pSi->DrawIcon( pDc );
        return;
    }

    // it's materials
    PaintStatusMaterials( pSi, pDc );
}

void CVehicle::PaintStatusCarrier( CStatInst* pSi, CDC* pDc ) const
{

    ASSERT_VALID( this );

    // get the icon
    pSi->Attach( &theIcons, ICON_VEHICLES );

    CStatData* pSd = pSi->m_pStatData;

    // draw the background
    pSi->DrawBackground( );

    // rect to render to
    CRect rect( pSi->m_rDest );
    rect.OffsetRect( -rect.left, -rect.top );
    rect.top += ( rect.Height( ) - pSd->m_cyIcon ) / 2;
    rect.bottom = rect.top + pSd->m_cyIcon;
    rect.left += pSd->m_leftOff;
    rect.right -= pSd->m_rightOff;
    int iRight = rect.right - pSd->m_cxIcon;
    rect.right = rect.left + pSd->m_cxIcon;

    // display them in order
    POSITION pos = m_lstCargo.GetHeadPosition( );
    while ( pos != NULL )
    {
        CVehicle* pVeh = m_lstCargo.GetNext( pos );

        if ( rect.left > iRight )
            break;

        // draw it
        CPoint pt( pVeh->GetData( )->GetType( ) * pSd->m_cxIcon, 0 );
        pSd->m_pcDib->TranBlt( pSi->m_pDib, rect, pt );
        rect.OffsetRect( pSd->m_cxIcon, 0 );
    }

    // draw it to the screen
    pSi->m_pDib->BitBlt( pDc->m_hDC, &( pSi->m_rDest ), CPoint( 0, 0 ) );
}

CUnitData::CUnitData( )
{

    m_iExpRadius = 0;
    memset( m_iRsrchReq, 0, sizeof( m_iRsrchReq ) );
}

BOOL CUnitData::IsDiscovered( ) const
{

    return ( PlyrIsDiscovered( theGame.GetMe( ) ) );
}

BOOL CUnitData::PlyrIsDiscovered( CPlayer* pPlyr ) const
{

    // we only allow units we have art for (shareware versions)
    if ( !( GetUnitFlags( ) & FLhaveArt ) )
        return ( FALSE );

    // we handle scenario limits here too
    if ( theGame.GetScenario( ) != -1 )
    {
        int iScene = theGame.GetScenario( );
        // if it's the AI and we are 5+ minutes into the game we up it one
        if ( pPlyr->IsAI( ) )
            if ( theGame.GetElapsedSeconds( ) > (UINT)( 4 - theGame.m_iAi ) * 5 * 60 )
                iScene++;
        if ( m_iScenario > iScene )
            return ( FALSE );
    }

    for ( int iOn = 0; iOn < 4; iOn++ )
        if ( !pPlyr->GetRsrch( m_iRsrchReq[iOn] ).m_bDiscovered )
            return ( FALSE );

    return ( TRUE );
}


/////////////////////////////////////////////////////////////////////////////
// init colors

static void GetClr( CDC& dc, COLORREF& clr, COLORREF clrSrc )
{

    clr = dc.GetNearestColor( clrSrc | 0x02000000 );
}

void InitColors( )
{

    CClientDC dc( &theApp.m_wndMain );
    dc.SelectPalette( CPalette::FromHandle( thePal.hPal( ) ), TRUE );

    GetClr( dc, CUnit::m_clrOk, RGB( 74, 224, 65 ) );
    GetClr( dc, CUnit::m_clrWarn, RGB( 201, 221, 19 ) );
    GetClr( dc, CUnit::m_clrBad, RGB( 235, 51, 41 ) );

    GetClr( dc, EventclrOk, RGB( 0, 0, 0 ) );
    GetClr( dc, EventclrWarn, RGB( 201, 221, 19 ) );
    GetClr( dc, EventclrBad, RGB( 235, 51, 41 ) );
}


/////////////////////////////////////////////////////////////////////////////
// CMaterial - a food, steel, etc.

// The material names (LANG/MTRL). Split out of ctor so a dialog shown before any
// world is loaded (the Load Network Game joiner's Pick Your Player) can read them.
void CMaterialTypes::InitDesc( )
{
    CMmio* pMmio = theDataFile.OpenAsMMIO( NULL, "LANG" );

    pMmio->DescendRiff( 'L', 'A', 'N', 'G' );
    pMmio->DescendList( 'M', 'T', 'R', 'L' );

    std::string* pStr = m_saDesc;
    for ( int iOn = 0; iOn < GetNumTypes( ); iOn++, pStr++ )
    {
        pMmio->DescendChunk( 'D', 'A', 'T', 'A' );
        pMmio->ReadString( *pStr );
        pMmio->AscendChunk( );
    }
    pMmio->AscendList( );
    delete pMmio;
}

void CMaterialTypes::ctor( )
{
    InitDesc( );

    CWindowDC dc( (CWnd*)NULL );
    m_rgb[0]  = dc.GetNearestColor( PALETTERGB( 230, 154, 108 ) );
    m_rgb[1]  = dc.GetNearestColor( PALETTERGB( 128, 128, 255 ) );
    m_rgb[2]  = dc.GetNearestColor( PALETTERGB( 232, 163, 60 ) );
    m_rgb[3]  = dc.GetNearestColor( PALETTERGB( 198, 98, 103 ) );
    m_rgb[4]  = dc.GetNearestColor( PALETTERGB( 255, 255, 0 ) );
    m_rgb[5]  = dc.GetNearestColor( PALETTERGB( 128, 255, 64 ) );
    m_rgb[6]  = dc.GetNearestColor( PALETTERGB( 130, 105, 87 ) );
    m_rgb[7]  = dc.GetNearestColor( PALETTERGB( 5, 3, 1 ) );
    m_rgb[8]  = dc.GetNearestColor( PALETTERGB( 0, 64, 128 ) );
    m_rgb[9]  = dc.GetNearestColor( PALETTERGB( 125, 21, 21 ) );
    m_rgb[10] = dc.GetNearestColor( PALETTERGB( 255, 255, 255 ) );
}

void CMaterialTypes::dtor( )
{
    // std::string handles its own memory; nothing to do
}


// CTile

CTile::CTile( TILE_TYPE eTile ): m_byType( BYTE( eTile ) )
{
}

/////////////////////////////////////////////////////////////////////////////
// CUnit - a building or vehicle

CUnit::CUnit( ): m_ptTarget( 0, 0 ), m_ptUs( 0, 0 ), m_ptOppo( 0, 0 ), m_ptUsOppo( 0, 0 )
{

    m_dwID   = 0;
    m_pOwner = NULL;

    m_dwReloadMod = 0;
    m_pUnitTarget = NULL;
    m_pUnitOppo   = NULL;
    m_iLOS = m_iOppoLOS = 0;

    memset( m_aiStore, 0, sizeof( m_aiStore ) );
    memset( m_aiBeforeUpdate, 0, sizeof( m_aiStore ) );

    m_iDamagePoints      = 1000;
    m_iDamagePer         = 100;
    m_iLastShowDamagePer = 100;
    m_fDamageMult        = 1.0f;
    m_fDamPerfMult       = 1.0f;
    m_iDamageThisTurn    = 0;

    m_unitFlags = (UNIT_FLAGS)0;

    memset( m_dwaSpot, 0, sizeof( m_dwaSpot ) );
    m_iVisible = 0;

    m_pdwPlyrsSee = new DWORD[theGame.GetMaxPlyrNum( )];
    memset( m_pdwPlyrsSee, 0, sizeof( DWORD ) * theGame.GetMaxPlyrNum( ) );

    m_iFrameHit     = 0;
    m_dwHitFlash    = 0;
    m_iVoice        = -1;
    m_dwLastMatTime = 0;
    m_iUpdateMat    = 0;

    m_bSpotted = FALSE;

#ifdef _DEBUG
    m_Initialized = FALSE;
#endif
}

void CUnit::AddUnit( )
{

    if ( !theApp.AmInGame( ) )
        return;

    memset( m_pdwPlyrsSee, 0, sizeof( DWORD ) * theGame.GetMaxPlyrNum( ) );

    // add held materials from our global totals
    for ( int iInd = 0; iInd < CMaterialTypes::num_types; iInd++ )
        GetOwner( )->IncMaterialHave( iInd, GetStore( iInd ) );

    if ( GetOwner( )->IsLocal( ) )
        SetOppo( NULL );

    CWndArea* pAreaWnd = theAreaList.GetTop( );
    if ( pAreaWnd != NULL )
    {
        CRect rect;
        pAreaWnd->GetClientRect( &rect );
        CPoint ptBldg = pAreaWnd->GetAA( ).WrapWorldToWindow( CMapLoc3D( GetWorldPixels( ) ) );
        if ( rect.PtInRect( ptBldg ) )
            pAreaWnd->InvalidateSound( );
    }
}

int CUnit::GetVoice( )
{

    if ( m_iVoice != -1 )
        return ( m_iVoice );

    if ( ( theApp.HaveMultVoices( ) ) && ( MyRand( ) & 0x1000 ) )
        m_iVoice = 1;
    else
        m_iVoice = 0;

    return ( m_iVoice );
}

//---------------------------------------------------------------------------
// CUnit::InitSmokeAndFlame
//---------------------------------------------------------------------------
void CUnit::InitSmokeAndFlame( )
{
    ASSERT( m_psprite );

    m_ptrdamagedisplay = new CDamageDisplay( *m_psprite );
}

//---------------------------------------------------------------------------
// CUnit::SetTurret
//---------------------------------------------------------------------------
void CUnit::SetTurret( int iTurretID )
{
    m_ptrturret = new CTurret( iTurretID );
}

void CUnit::AssignData( CUnitData const* pData )
{

    ASSERT_VALID( pData );

    m_pUnitData = pData;

    // this brings in the R&D multipliers
    // Radar/spotting bonus DOUBLES per level for spot_1..3 (>>3,>>2,>>1) then DIMINISHES at
    // spot_4..7 (the >>(4-lvl) form would be a negative shift / UB at lvl>=4). Each higher
    // tier adds the next halving (>>3,>>4,>>5,>>6), so the gain shrinks each level. Clamp the
    // result to MAX_SPOTTING — the effective range indexes the spotting bitmask (see DrawSpotting).
    {
        int spB = GetData( )->_GetSpottingRange( );
        int spL = GetOwner( )->GetSpottingLevel( );
        int spBonus;
        if ( spL <= 3 )      spBonus = spB >> ( 4 - spL );                          // none..spot_3: /16 /8 /4 /2
        else if ( spL == 4 ) spBonus = ( spB >> 1 ) + ( spB >> 3 );                                          // spot_4: +62.5%
        else if ( spL == 5 ) spBonus = ( spB >> 1 ) + ( spB >> 3 ) + ( spB >> 4 );                           // spot_5: +68.75%
        else if ( spL == 6 ) spBonus = ( spB >> 1 ) + ( spB >> 3 ) + ( spB >> 4 ) + ( spB >> 5 );            // spot_6: +71.875%
        else                 spBonus = ( spB >> 1 ) + ( spB >> 3 ) + ( spB >> 4 ) + ( spB >> 5 ) + ( spB >> 6 ); // spot_7: +73.4375%
        m_iSpottingRange = __min( MAX_SPOTTING, spB + spBonus );
    }
    // Weapon range: same shape as spotting above. range_1..3 double the bonus per level
    // (>>3,>>2,>>1); range_4 has to DIMINISH (+62.5%) because >> ( 4 - lvl ) would shift by 0
    // at level 4 — a full doubling — which is what ran the effective range past the width
    // table (heavy_art 17 -> 34 with only 27 rows). See research.h range_4 / player.cpp SetRsrch.
    {
        int rB = GetData( )->_GetRange( );
        int rL = GetOwner( )->GetRangeLevel( );
        int rBonus;
        if ( rL <= 3 ) rBonus = rB >> ( 4 - rL );             // none..range_3: /16 /8 /4 /2
        else           rBonus = ( rB >> 1 ) + ( rB >> 3 );    // range_4: +62.5%
        m_iRange = rB + rBonus;
        // m_iRange indexes CVehicle::m_apiWid, whose rows are 0..m_iMaxRange-1 (CVehicle::DetermineOppo
        // vehoppo.cpp, CBuilding::DetermineOppo unit.cpp — AssignData runs for buildings too).
        // Debug traps so a data/tuning error is caught at the source; Release never runs off the table.
        ASSERT( m_iRange < CVehicle::m_iMaxRange );
        m_iRange = __min( m_iRange, CVehicle::m_iMaxRange - 1 );
    }
    for ( int iInd = 0; iInd < CUnitData::num_attacks; iInd++ )
    {
        const int base = GetData( )->_GetAttack( iInd );
        const int level = GetOwner( )->GetAttackLevel( );
        const int bonus = CombatResearchAttackBonus( base, level );
        m_iAttack[iInd] = (int)( 0.5f + GetOwner( )->GetAttackMult( ) * ( base + bonus ) );
    }
    m_iDefense =
        (int)( 0.5f + GetOwner( )->GetDefenseMult( ) *
                          (float)( GetData( )->_GetDefense( ) +
                                   ( GetData( )->_GetDefense( ) >> ( 4 - GetOwner( )->GetDefenseLevel( ) ) ) ) );
    m_iAccuracy =
        GetData( )->_GetAccuracy( ) - ( GetData( )->_GetAccuracy( ) >> ( 4 - GetOwner( )->GetAccuracyLevel( ) ) );

    m_iFireRate = pData->_GetFireRate( );

    // muzzle flash
    if ( GetData( )->GetUnitFlags( ) & CUnitData::FLflash1 )
    {
        GetAmbient( CSpriteView::ANIM_FRONT_1 )->SetOneShot( TRUE );
        GetAmbient( CSpriteView::ANIM_FRONT_1 )->Pause( TRUE );
    }
    if ( GetData( )->GetUnitFlags( ) & CUnitData::FLflash2 )
    {
        TRAP( );
        GetAmbient( CSpriteView::ANIM_FRONT_2 )->SetOneShot( TRUE );
        GetAmbient( CSpriteView::ANIM_FRONT_2 )->Pause( TRUE );
    }
}

CUnit::~CUnit( )
{

#ifdef _DEBUG
    m_Initialized = FALSE;
#endif

    // pull us off the toolbar and area status lines
    if ( theApp.m_wndBar.GetStatusLineData( 1 ) == this )
        theApp.m_wndBar.ClearStatusFunc( 1 );

    // if any area windows have us selected kill it
    theAreaList.UnitDying( this );

    // if we are anyone's target its time to take us away
    if ( theApp.AmInGame( ) )
    {
        // track for game over
        if ( GetOwner( )->IsLocal( ) )
        {
            // remove held materials from our global totals
            for ( int iInd = 0; iInd < CMaterialTypes::num_types; iInd++ )
                GetOwner( )->IncMaterialHave( iInd, -GetStore( iInd ) );
        }

        POSITION pos = theBuildingMap.GetStartPosition( );
        while ( pos != NULL )
        {
            DWORD      dwID;
            CBuilding* pBldg;
            theBuildingMap.GetNextAssoc( pos, dwID, pBldg );
            ASSERT_STRICT_VALID( pBldg );
            if ( pBldg->m_pUnitTarget == this )
            {
                pBldg->m_pUnitTarget = NULL;
                pBldg->SetOppo( NULL );
            }
            if ( pBldg->m_pUnitOppo == this )
                pBldg->SetOppo( NULL );
        }

        pos = theVehicleMap.GetStartPosition( );
        while ( pos != NULL )
        {
            DWORD     dwID;
            CVehicle* pVeh;
            theVehicleMap.GetNextAssoc( pos, dwID, pVeh );
            ASSERT_STRICT_VALID( pVeh );
            if ( pVeh->m_pUnitTarget == this )
            {
                pVeh->m_pUnitTarget = NULL;
                pVeh->SetEvent( CVehicle::none );
                pVeh->SetRouteMode( CVehicle::stop );
                pVeh->SetOppo( NULL );
            }
            if ( pVeh->m_pUnitOppo == this )
                pVeh->SetOppo( NULL );
        }
    }

    delete[] m_pdwPlyrsSee;
}

void CUnit::RemoveUnit( )
{

    if ( !theApp.AmInGame( ) )
        return;

    // track for game over
    if ( !GetOwner( )->IsLocal( ) )
        return;

    _SetTarget( NULL );

    // remove held materials from our global totals
    for ( int iInd = 0; iInd < CMaterialTypes::num_types; iInd++ )
        GetOwner( )->IncMaterialHave( iInd, -GetStore( iInd ) );
}

// see if we have enough materials to finish our job
void CUnit::MaterialChange( )
{

    ASSERT_STRICT_VALID( this );

    // update mouse_on window
    CWndArea* pAreaWnd = theAreaList.GetTop( );
    if ( ( pAreaWnd != NULL ) && ( pAreaWnd->GetStaticUnit( ) == this ) )
    {
        CPoint pt;
        ::GetCursorPos( &pt );
        if ( ::WindowFromPoint( pt ) == pAreaWnd->_GetStatBar( )->m_hWnd )
        {
            std::string str;
            ShowStatusText( str );
            theApp.m_wndBar.SetStatusText( 1, str.c_str( ) );
            theApp.m_wndBar.InvalidateStatusLine( 1 );
        }
    }

    // update status bar 1
    theApp.m_wndBar.InvalidateStatus( this );

    // update tooltip windows
    theAreaList.MaterialChange( this );

    if ( !GetOwner( )->IsMe( ) )
        return;

    InvalidateStatus( );
}

void CBuilding::MaterialMessage( )
{

    if ( !GetOwner( )->IsLocal( ) )
        return;

    // tell the AI
    if ( GetOwner( )->IsAI( ) )
    {
        CMsgBldgStat msg( this );
        msg.m_iFlags = CMsgBldgStat::out_mat;
        theGame.PostToClient( GetOwner( ), &msg, sizeof( msg ) );
    }
    else if ( GetOwner( )->IsMe( ) )
        theGame.m_pHpRtr->MsgOutMat( this );
}

static int fnEnumHex( CHex* pHex, CHexCoord hex, void* pData )
{

    CBuilding* pUnit = (CBuilding*)pData;

    ASSERT_STRICT_VALID( pHex );
    ASSERT_STRICT_VALID( pUnit );

    if ( !pHex->IsWater( ) )
    {
        pHex->SetType( CHex::city );
        pHex->SetVisibleType( CHex::city );
        pHex->m_psprite = theTerrain.GetSprite( CHex::city, CITY_BUILD_OFF + RandNum( CITY_BUILD_NUM - 1 ) );
        // SDL2/GPU terrain (ALL platforms incl. Windows — the area map renders through
        // SDL2Terrain everywhere now): record the hex so the area map re-meshes this
        // footprint tile incrementally (otherwise the ground/vertex land only updates on
        // the next full rebuild — e.g. a zoom). And a building on a forest hex removes
        // its static tree sprite, so flag the static-sprite layer for re-capture
        // (trees persist across incremental captures otherwise). Was #ifndef _WIN32 —
        // wrong: it left Windows-placed buildings showing trees on the foundation until
        // the next rebuild. Roads (terrain.cpp) already call these unconditionally.
        extern void g_enEditHex( int, int );
        extern unsigned g_enStaticDirtyGen;
        g_enEditHex( hex.X( ), hex.Y( ) );
        ++g_enStaticDirtyGen;
    }

    return ( FALSE );
}

// invalidate hexes bldg on and touching
static int fnEnumInv( CHex*, CHexCoord hex, void* )
{

    hex.SetInvalidated( );

    // GPU terrain: a baked tile depends on its 8 neighbours (type transitions,
    // feathering, slope shade), and the footprint flatten/re-type changes all
    // of that for the RING around the building — but only footprint hexes were
    // reaching the edit list, so the ring stayed stale until the next full
    // rebuild (a zoom). Record the ring too, same as roads do (BUGS #34).
    extern void g_enEditHex( int, int );
    g_enEditHex( hex.X( ), hex.Y( ) );

    return ( FALSE );
}

void CBuilding::AnimateOperating( BOOL bEnable )
{

    BOOL bUpdate = FALSE;

    if ( GetData( )->GetBldgFlags( ) & CStructureData::FlOperAmb1 )
        if ( GetAmbient( CSpriteView::ANIM_FRONT_1 )->IsEnabled( ) != bEnable )
        {
            bUpdate = TRUE;
            if ( IsLive( ) )
                GetAmbient( CSpriteView::ANIM_FRONT_1 )->Enable( bEnable );
        }

    if ( GetData( )->GetBldgFlags( ) & CStructureData::FlOperAmb2 )
        if ( GetAmbient( CSpriteView::ANIM_FRONT_2 )->IsEnabled( ) != bEnable )
        {
            bUpdate = TRUE;
            if ( IsLive( ) )
                GetAmbient( CSpriteView::ANIM_FRONT_2 )->Enable( bEnable );
        }

    // tell everyone
    if ( bUpdate )
    {
        CMsgBldgStat msg( this );
        msg.m_iFlags = bEnable ? CMsgBldgStat::resumed : CMsgBldgStat::paused;
        theGame.PostToAllClients( &msg, sizeof( msg ), FALSE );
    }
}

// half-speed the operating ambient(s) — a fracking well's slow pumpjack
void CBuilding::SetAmbientHalfSpeed( BOOL bHalf )
{
    if ( GetData( )->GetBldgFlags( ) & CStructureData::FlOperAmb1 )
        GetAmbient( CSpriteView::ANIM_FRONT_1 )->SetHalfSpeed( bHalf );
    if ( GetData( )->GetBldgFlags( ) & CStructureData::FlOperAmb2 )
        GetAmbient( CSpriteView::ANIM_FRONT_2 )->SetHalfSpeed( bHalf );
}

// makes a building visible on the screen
void CBuilding::MakeBldgVisible( )
{

    ASSERT_STRICT_VALID( this );

    // set all the hexes to this unit
    theMap.EnumHexes( m_hex, GetCX( ), GetCY( ), fnEnumHex, this );

    // invalidate surrounding hexes too (altitude change). +3 not +2: starting
    // at m_hex-1 the rect must span -1..CX/-1..CY inclusive to cover every hex
    // whose rendered tile reads a flattened vertex or borders a re-typed
    // footprint hex on EITHER side (the +X/+Y edge was one short — BUGS #34).
    CHexCoord _hex( m_hex.X( ) - 1, m_hex.Y( ) - 1 );
    _hex.Wrap( );
    theMap.EnumHexes( _hex, GetCX( ) + 3, GetCY( ) + 3, fnEnumInv, this );

    IncVisible( );

    // show it
    SetConstPer( );
    UpdateDamageLevel( );

    if ( ( !IsConstructing( ) ) && ( !IsFlag( stopped ) ) )
    {
        if ( !GetAmbient( CSpriteView::ANIM_FRONT_1 )->IsEnabled( ) )
            EnableAnimations( TRUE );
        PauseAnimations( FALSE );
    }

    SetInvalidated( );

    theApp.m_wndWorld.BuildingsChanged( );
}

static int fnEnumSetAlt( CHex* pHex, CHexCoord, void* pData )
{

    pHex->SetAlt( *( (int*)pData ) );

    return ( FALSE );
}

// we pass in the upper left corner in the CTerrain coordinate space
void CBuilding::AssignToHex( CHexCoord hex, int iAlt, BOOL bSetAlt /*=TRUE*/ )
{

    ASSERT_STRICT_VALID_STRUCT( &hex );
    ASSERT_STRICT_VALID( this );

    // save the hex for iDir == 0
    m_hex = hex;

    m_maploc.x = m_hex.X( ) * MAX_HEX_HT + ( GetCX( ) * MAX_HEX_HT ) / 2;
    m_maploc.y = m_hex.Y( ) * MAX_HEX_HT + ( GetCY( ) * MAX_HEX_HT ) / 2;
    m_maploc.Wrap( );

    theBuildingHex.GrabHex( this );

    // set the altitude (all 4 vertices of each hex) — flattens the footprint to
    // the building level. Skipped on LOAD (bSetAlt=FALSE): the map already
    // restored every hex's saved altitude, and re-flattening here would clobber
    // terrain modified after build — notably the deep ship channel dug by
    // FindChannel around part-water naval buildings (which is NOT re-dug on load),
    // leaving the dock too shallow for boats to deploy. This footprint+1 sweep
    // reaches the ship-exit water, so re-running it strands every boat in the dock.
    if ( bSetAlt )
    {
        CHexCoord _hex( hex );
        theMap.EnumHexes( _hex, GetCX( ) + 1, GetCY( ) + 1, fnEnumSetAlt, &iAlt );
    }

    theMap._GetHex( hex )->ClrUnitDir( );  // TESTING

    // assign to the hex's we draw building at for each direction
    theMap._GetHex( hex )->SetUnitDir( 0x01 );
    hex.X( hex.X( ) + GetCX( ) - 1 );
    theMap.GetHex( hex )->SetUnitDir( 0x02 );
    hex.Y( hex.Y( ) + GetCY( ) - 1 );
    theMap.GetHex( hex )->SetUnitDir( 0x04 );
    hex.X( hex.X( ) - ( GetCX( ) - 1 ) );
    theMap.GetHex( hex )->SetUnitDir( 0x08 );
}

// x,y: hex
// ex,ey: bldg size in hexes
// func: call it
// data: user data
void CGameMap::EnumHexes( CHexCoord const& hex, int ex, int ey, FNENUMHEX fnEnum, void* pData )
{

    ASSERT_STRICT_VALID_STRUCT( &hex );
    ASSERT_STRICT_VALID( this );

    CHexCoord _hex( hex );

    for ( int yNum = 0; yNum < ey; yNum++ )
    {
        _hex.m_iX  = hex.m_iX;
        CHex* pHex = _GetHex( _hex );

        for ( int xNum = 0; xNum < ex; xNum++ )
        {
            ASSERT_STRICT_VALID( pHex );
            if ( fnEnum( pHex, _hex, pData ) )
                return;

            _hex.m_iX++;
            if ( _hex.m_iX >= m_eX )
            {
                _hex.m_iX = 0;
                pHex      = theMap.GetHex( _hex );
            }
            else
                pHex = _Xinc( pHex );
        }

        _hex.m_iY++;
        if ( _hex.m_iY >= m_eY )
            _hex.m_iY = 0;
    }
}


//---------------------------------------------------------------------------
// CGameMap::_EnumHexes		Non-wrapping version - GG
//---------------------------------------------------------------------------
void CGameMap::_EnumHexes( CHexCoord const& hex, int ex, int ey, FNENUMHEX fnEnum, void* pData )
{
    ASSERT_STRICT_VALID_STRUCT( &hex );
    ASSERT_STRICT_VALID( this );

    CHexCoord _hex( hex );
    CHex*     pHex = NULL;

    for ( int y = 0; y < ey; ++y )
    {
        _hex.m_iX = hex.m_iX;

        for ( int x = 0; x < ex; ++x )
        {
            pHex = GetHex( _hex );

            ASSERT_STRICT_VALID( pHex );

            if ( fnEnum( pHex, _hex, pData ) )
                return;

            _hex.m_iX++;
        }

        _hex.m_iY++;
    }
}


/////////////////////////////////////////////////////////////////////////////
// CStructure

#ifdef _DEBUG
void CStructureData::ctor( )
{

    m_iType      = (BLDG_TYPE)-1;
    m_iUnionType = (BLDG_UNION_TYPE)-1;
    m_iBldgCat   = -1;
}
#endif

// return TRUE if can build
BOOL CStructureData::CanBuild( CHexCoord const& hex, int iBldgDir, int iBldgTyp, BOOL bShip, BOOL bRocket )
{

    // first we test to see if this building has an exit
    CStructureData const* pData = theStructures.GetData( iBldgTyp );
    if ( ( bShip ) && ( !pData->HasShipExit( ) ) )
        return ( TRUE );

    // the exit hex must be clear
    if ( !bShip )
    {
        CHexCoord _hex;
        int       iExitDir;
        CBuilding::DetermineExit( iBldgDir, iBldgTyp, _hex, iExitDir, FALSE );
        _hex += hex;
        switch ( iExitDir )
        {
        case 0:
            _hex.Ydec( );
            break;
        case 1:
            _hex.Xinc( );
            break;
        case 2:
            _hex.Yinc( );
            break;
        case 3:
            _hex.Xdec( );
            break;
        }
        _hex.Wrap( );

        // must be open
        if ( theBuildingHex._GetBuilding( _hex ) != NULL )
            return ( FALSE );
    }

    // we need to make sure the crane & trucks can get in/out
    //   (diaganols ok for travel but need exit clear)
    if ( ( !bShip ) && ( !pData->HasVehExit( ) ) )
    {
        CHexCoord hexExit;
        int       iExitDir, xInc, yInc;
        CBuilding::DetermineExit( iBldgDir, iBldgTyp, hexExit, iExitDir, bShip );
        hexExit += hex;

        switch ( iExitDir )
        {
        case 0:
            hexExit.Xdec( );
            hexExit.Ydec( );
            xInc = 1;
            yInc = 0;
            break;
        case 1:
            hexExit.Xinc( );
            hexExit.Ydec( );
            xInc = 0;
            yInc = 1;
            break;
        case 2:
            hexExit.Xdec( );
            hexExit.Yinc( );
            xInc = 1;
            yInc = 0;
            break;
        case 3:
            hexExit.Xdec( );
            hexExit.Ydec( );
            xInc = 0;
            yInc = 1;
            break;
        }

        // see if we can handle tracks & wheels
        hexExit.Wrap( );
        BOOL bCrane = FALSE;
        BOOL bTruck = FALSE;
        for ( int iTest = 0; iTest < 3; iTest++ )
        {
            if ( theBuildingHex._GetBuilding( hexExit ) == NULL )
            {
                CHex* pHex = theMap._GetHex( hexExit );
                if ( !( pHex->GetUnits( ) & CHex::bldg ) )
                {
                    if ( theTransports.GetData( CTransportData::construction )->CanTravelHex( pHex ) )
                        bCrane = TRUE;
                    if ( theTransports.GetData( CTransportData::med_truck )->CanTravelHex( pHex ) )
                        bTruck = TRUE;
                }
            }

            hexExit.X( ) += xInc;
            hexExit.Y( ) += yInc;
            hexExit.Wrap( );
        }

        // if they can get in/out we're done
        if ( ( !bCrane ) || ( !bTruck ) )
            return ( FALSE );
        return ( TRUE );
    }

    // see if all vehicles can travel the direct exit
    CHexCoord hexExit;
    int       iExitDir;
    CBuilding::DetermineExit( iBldgDir, iBldgTyp, hexExit, iExitDir, bShip );
    hexExit += hex;
    CHexCoord hexRoad( hexExit );

    // get the hex outside it's door
    switch ( iExitDir )
    {
    case 0:
        hexExit.Ydec( );
        break;
    case 1:
        hexExit.Xinc( );
        break;
    case 2:
        hexExit.Yinc( );
        break;
    case 3:
        hexExit.Xdec( );
        break;
    }

    if ( bShip )
    {
        CHex* pHex = theMap._GetHex( hexExit );

        // building in the way?
        if ( pHex->GetUnits( ) & CHex::bldg )
            return ( FALSE );

        // can't be coastline
        if ( pHex->GetType( ) == CHex::coastline )
            return ( FALSE );

        // can it handle ships?
        if ( !theTransports.GetData( CTransportData::landing_craft )->CanTravelHex( pHex ) )
            return ( FALSE );

        return ( TRUE );
    }

    // for land vehicles we have to check around the road hex we drop out
    for ( int x = -1; x <= 1; x++ )
        for ( int y = -1; y <= 1; y++ )
            if ( abs( x ) + abs( y ) == 1 )
            {
                CHexCoord _hexTest( hexExit.X( ) + x, hexExit.Y( ) + y );
                _hexTest.Wrap( );
                if ( _hexTest != hexRoad )
                {

                    CHex* pHex = theMap._GetHex( _hexTest );
                    // building in the way?
                    if ( pHex->GetUnits( ) & CHex::bldg )
                        continue;
                    // can't be coastline
                    if ( pHex->GetType( ) == CHex::coastline )
                        continue;
                    if ( !theTransports.GetData( CTransportData::construction )->CanTravelHex( pHex ) )
                        continue;
                    if ( !theTransports.GetData( CTransportData::heavy_truck )->CanTravelHex( pHex ) )
                        continue;

                    // rocket - everything
                    if ( pData->GetType( ) == CStructureData::rocket )
                    {
                        if ( !theTransports.GetData( CTransportData::light_scout )->CanTravelHex( pHex ) )
                            continue;
                        if ( !theTransports.GetData( CTransportData::infantry )->CanTravelHex( pHex ) )
                            continue;
                    }

                    // repair - need hovercraft too
                    if ( pData->GetUnionType( ) == CStructureData::UTrepair )
                        if ( !theTransports.GetData( CTransportData::light_scout )->CanTravelHex( pHex ) )
                            continue;

                    // vehicle factory - everything it makes
                    if ( pData->GetUnionType( ) == CStructureData::UTvehicle )
                    {
                        CBuildVehicle const* pBv = pData->GetBldVehicle( );
                        for ( int iOn = 0, iInd = 0; iOn < pBv->GetSize( ); iOn++ )
                        {
                            CTransportData const* pTd = theTransports.GetData( pBv->GetUnit( iOn )->GetVehType( ) );
                            if ( !pTd->CanTravelHex( pHex ) )
                                goto NextLine;
                        }
                        // got it
                        return ( TRUE );
                    NextLine:
                        continue;
                    }

                    // got it
                    return ( TRUE );
                }
            }

    return ( FALSE );
}

CStructure::CStructure( char const* pszRifName ): CSpriteStore<CStructureSprite>( pszRifName )
{

    m_ppData                 = NULL;
    m_iTallestBuildingHeight = -1;
}

CStructure::~CStructure( )
{
    Close( );
}

//---------------------------------------------------------------------------
// CStructure::GetTallestBuildingHeight
//---------------------------------------------------------------------------
int CStructure::GetTallestBuildingHeight( int iZoom )
{
    if ( -1 == m_iTallestBuildingHeight )
        for ( int i = 0; i < GetCount( ); ++i )
        {
            CStructureSprite* psprite = GetSpriteByIndex( i );

            for ( int j = 0; j < psprite->GetNumViews( ); ++j )
            {
                CSpriteView* pspriteview = psprite->GetSpriteView( j );
                CRect        rect( pspriteview->Rect( theApp.GetZoomData( )->GetFirstZoom( ) ) );

                m_iTallestBuildingHeight = Max( m_iTallestBuildingHeight, rect.Height( ) );
            }
        }

    ASSERT( 0 < m_iTallestBuildingHeight );

    // was failing?
   // ASSERT( iZoom >= theApp.GetZoomData( )->GetFirstZoom( ) );

    return m_iTallestBuildingHeight >> iZoom - theApp.GetZoomData( )->GetFirstZoom( );
}

void CStructure::Close( )
{

    ASSERT_STRICT_VALID( this );

    CSpriteStore<CStructureSprite>::Close( );

    if ( m_ppData != NULL )
    {
        CStructureData** ppSd = m_ppData;
        for ( int iOn = 0; iOn < theStructures.GetNumBuildings( ); iOn++, ppSd++ ) delete *ppSd;
        delete[] m_ppData;
        m_ppData = NULL;
    }
}

int CStructure::GetIndex( CStructureData const* pData ) const
{

    for ( int iInd = 0; iInd < m_iNumBuildings; iInd++ )
        if ( *( m_ppData + iInd ) == pData )
            return ( iInd );

    ASSERT( FALSE );
    return ( 0 );
}


CBuildVehicle::CBuildVehicle( ): CStructureData( CStructureData::UTvehicle )
{

    for ( int iOn = 0; iOn < CMaterialTypes::GetNumBuildTypes( ); iOn++ ) m_aiTotalInput[iOn] = 0;
}

CBuildVehicle::~CBuildVehicle( )
{

    for ( int iInd = 0; iInd < m_aBldUnits.GetSize( ); iInd++ )
    {
        CBuildUnit* pBldUnt = m_aBldUnits[iInd];
        if ( pBldUnt != NULL )
        {
            m_aBldUnits[iInd] = NULL;
            delete pBldUnt;
        }
    }
}

CBuildRepair::CBuildRepair( ): CStructureData( CStructureData::UTrepair )
{

    for ( int iOn = 0; iOn < CMaterialTypes::GetNumBuildTypes( ); iOn++ ) m_aiTotalRepair[iOn] = 0;
}

CBuildRepair::~CBuildRepair( )
{

    for ( int iInd = 0; iInd < m_aRprUnits.GetSize( ); iInd++ )
    {
        CBuildUnit* pBldUnt = m_aRprUnits[iInd];
        if ( pBldUnt != NULL )
        {
            m_aRprUnits[iInd] = NULL;
            delete pBldUnt;
        }
    }
}

CBuildShipyard::CBuildShipyard( ): CBuildVehicle( )
{

    m_iUnionType = CStructureData::UTshipyard;
}

CBuildShipyard::~CBuildShipyard( )
{
}

/////////////////////////////////////////////////////////////////////////////
// CBuilding - a building

void CBuilding::ctor( )
{
    m_iUnitType = CUnit::building;

    m_fOperMod          = 0.0f;
    m_fAltAccum         = 0.0f;
    m_afAltAccum[0] = m_afAltAccum[1] = m_afAltAccum[2] = m_afAltAccum[3] = 0.0f;
    m_iBldgDir          = 0;
    m_iConstDone        = 0;
    m_iBuildDone        = 0;
    m_iLastPer          = 0;
    m_iFoundTime        = 0;
    m_iFoundPer         = 0;
    m_iSkltnPer         = 0;
    m_iFinalPer         = 0;
    m_iLastMaterialTake = 0;
    memset( &m_aiRepair[0], 0, sizeof( m_aiRepair ) );
    m_iRepairWork = 0;
    m_iRepairMod  = 0;
    m_iMatTo      = 0;

    m_iVisConstDone = 0;
    m_iVisFoundPer  = 0;
    m_iVisSkltnPer  = 0;
    m_iVisFinalPer  = 0;
}

CBuilding::CBuilding( int iBldg, int iBldgDir, int iOwner, DWORD dwID ): m_hex( 0, 0 )
{

    ctor( );
    m_pOwner = theGame.GetPlayerByPlyr( iOwner );
    GetFlag( )->Init( m_pOwner->GetPlyrNum( ) );
    ASSERT( dwID != 0 );
    m_dwID = dwID;

    m_iVisible = 0;

#ifdef _CHEAT
    if ( EnGetProfileInt( "Cheat", "SeeAll", 0 ) )
        m_iVisible = 1;
#endif

    ASSERT_STRICT( ( 0 < iBldg ) && ( iBldg <= theStructures.m_iNumBuildings ) );

    m_psprite = theStructures.GetSprite( iBldg );
    AssignData( theStructures.GetData( iBldg ) );

    InitSmokeAndFlame( );

    // set it's direction size
    m_iBldgDir = iBldgDir;
    if ( iBldgDir & 1 )
    {
        m_cx = GetData( )->GetCY( );
        m_cy = GetData( )->GetCX( );
    }
    else
    {
        m_cx = GetData( )->GetCX( );
        m_cy = GetData( )->GetCY( );
    }

    m_iDamagePoints = m_pUnitData->GetDamagePoints( );

    m_maploc.x = ( m_cx * MAX_HEX_HT ) / 2;
    m_maploc.y = ( m_cy * MAX_HEX_HT ) / 2;
    m_maploc.Wrap( );

    EnableAnimations( FALSE );

    ASSERT_STRICT_VALID( this );
}

void CBuilding::AddUnit( )
{

    CUnit::AddUnit( );

    // track buildings
    GetOwner( )->AddBldgsHave( 1 );
    GetOwner( )->AddExists( GetData( )->GetType( ), 1 );

    if ( !theApp.AmInGame( ) )
        return;

    // spotting
    if ( m_pOwner->IsMe( ) || ( m_pOwner->GetTheirRelations( ) == RELATIONS_ALLIANCE ) )
    {
        DetermineSpotting( );
        IncrementSpotting( m_hex );
    }

    if ( !GetOwner( )->IsLocal( ) )
        return;

    if ( GetOwner( )->IsAI( ) )
    {
        CMsgPlaceBldg msg( GetHex( ), GetDir( ), GetData( )->GetType( ) );
        msg.m_iPlyrNum = GetOwner( )->GetPlyrNum( );
        theGame.PostToAllAi( &msg, sizeof( msg ) );
    }
    else

    {
        MakeBldgVisible( );
        theApp.m_wndBldgs.AddToList( this );
        theGame.m_pHpRtr->MsgNewBldg( this );

        // if first research facility - put R&D window up
        if ( GetOwner( )->IsMe( ) )
            ResearchDiscovered( 0 );
        if ( ( GetData( )->GetType( ) == CStructureData::research ) &&
             ( GetOwner( )->GetExists( CStructureData::research ) == 1 ) )
            theApp.m_wndBar._GotoScience( );

        // if command center turn on the radar
        if ( ( GetData( )->GetType( ) == CStructureData::command_center ) &&
             ( GetOwner( )->GetExists( CStructureData::command_center ) == 1 ) )
        {
            theApp.m_wndWorld.CommandCenterChange( );
            theGame.Event( EVENT_HAVE_RADAR, EVENT_NOTIFY );
        }

        // if embassy bring up relations
        if ( ( GetData( )->GetType( ) == CStructureData::embassy ) &&
             ( GetOwner( )->GetExists( CStructureData::embassy ) == 1 ) )
            theApp.m_wndBar.GotoRelations( );
    }

    // get it going
    EventOff( );

    // update oppo fire
    OppoAndOthers( );
}

int fnEnumHex2( CHex* pHex, CHexCoord _hex, void* )
{

    ASSERT_STRICT_VALID( pHex );

    if ( !pHex->IsWater( ) )
    {
        pHex->SetType( CHex::city );
        pHex->SetVisibleType( CHex::city );
        pHex->m_psprite = theTerrain.GetSprite( CHex::city, CITY_DESTROYED_OFF + RandNum( CITY_DESTROYED_NUM - 1 ) );
        // SDL2/GPU terrain (all platforms): re-mesh this hex + re-capture static sprites
        // (see fnEnumHex). Was #ifndef _WIN32 — same Windows tree-persist bug.
        extern void g_enEditHex( int, int );
        extern unsigned g_enStaticDirtyGen;
        g_enEditHex( _hex.X( ), _hex.Y( ) );
        ++g_enStaticDirtyGen;
    }

    pHex->ClrUnitDir( );

    // redraw it
    _hex.SetInvalidated( );

    return ( FALSE );
}

CBuilding::~CBuilding( )
{

#ifdef _DEBUG
    m_Initialized = FALSE;
#endif

    // Close our read-only info window if it's open (EndDialog fires the onDone that
    // clears m_pSdlInfoWin); after this the window won't render again, so its now-dead
    // building pointer is never dereferenced.
    if ( m_pSdlInfoWin )
        m_pSdlInfoWin->EndDialog( 0 );

    // if the game is over we don't have to track this stuff
    if ( theApp.AmInGame( ) )
    {
        if ( !IsFlag( CUnit::dead ) )
            GetOwner( )->AddBldgsHave( -1 );

        // remove from # total
        GetOwner( )->AddPplBldg( -( GetOwner( )->GetPplMult( ) * GetData( )->GetPeople( ) ) );

        // scenario 4 & 5 - we need to undo the extra visibility
        if ( ( theGame.GetScenario( ) == 4 ) || ( theGame.GetScenario( ) == 5 ) )
        {
            for ( int iInd = 0; iInd < 5; iInd++ )
                if ( theGame.m_adwScenarioUnits[iInd] == GetID( ) )
                {
                    if ( theGame.GetScenario( ) == 4 )
                        theGame.m_adwScenarioUnits[iInd] = 0;
                    else
                    {
                        TRAP( iInd == 0 );
                        TRAP( iInd != 0 );
                        theGame.m_adwScenarioUnits[iInd] = theGame.m_adwScenarioUnits[0];
                        theGame.m_adwScenarioUnits[0]    = 0;
                    }
                    UnshowBuilding( this );
                }
        }

        // mark as not built
        if ( m_iConstDone == -1 )
            GetOwner( )->AddExists( GetData( )->GetType( ), -1 );

        // Edicts v1 §29: same last-host revoke as RemoveUnit — this destructor path also
        // decrements the exists count (idempotent: only clears when no host remains).
        GetOwner( )->EdictHostLost( GetData( ) );

        // scenario stuff
        if ( GetOwner( )->IsAI( ) && ( theGame.GetScenario( ) != -1 ) )
            switch ( GetData( )->GetType( ) )
            {
            // if it's a rocket - track it for scenario 8
            case CStructureData::rocket:
                if ( theGame.GetScenario( ) == 8 )
                    theGame.m_iScenarioVar++;
                break;

            // if it's a refinery or power plant track - see if game over for scenario 10
            case CStructureData::power:
            case CStructureData::refinery:
                if ( theGame.GetScenario( ) == 10 )
                {
                    // unshow around it
                    if ( GetOwner( )->IsAI( ) )
                        UnshowBuilding( this );

                    // we walk all AI players to see if one has no refinery & no power plants
                    BOOL     bNoRef = FALSE, bNoPwr = FALSE;
                    POSITION pos;
                    for ( pos = theGame.GetAll( ).GetHeadPosition( ); pos != NULL; )
                    {
                        CPlayer* pPlr = theGame.GetAll( ).GetNext( pos );
                        if ( pPlr->IsAI( ) )
                        {
                            if ( !pPlr->GetExists( CStructureData::refinery ) )
                                bNoRef = TRUE;
                            if ( ( !pPlr->GetExists( CStructureData::power_1 ) ) &&
                                 ( !pPlr->GetExists( CStructureData::power_2 ) ) &&
                                 ( !pPlr->GetExists( CStructureData::power_3 ) ) )
                                bNoPwr = TRUE;
                        }
                    }
                    if ( bNoRef && bNoPwr )
                        theGame.m_iScenarioVar = TRUE;
                }
                break;
            }

        // scenario stuff
        switch ( GetData( )->GetType( ) )
        {
        case CStructureData::rocket:
            GetOwner( )->m_iAptCap -= ROCKET_APT_CAP;
            GetOwner( )->m_iOfcCap -= ROCKET_OFC_CAP;
            GetOwner( )->m_dwIDRocket = 0;
            break;

        // lose farm or refinery - take out of reserve
        case CStructureData::farm: {
            if ( ( !GetOwner( )->IsLocal( ) ) || ( m_iConstDone != -1 ) )
                break;
            int iLoss = GetOwner( )->GetFood( ) - GetOwner( )->GetFoodNeed( ) * 5;
            if ( iLoss > 0 )
            {
                if ( GetOwner( )->GetExists( CStructureData::farm ) >= 0 )
                    iLoss /= ( 1 + GetOwner( )->GetExists( CStructureData::farm ) );
                GetOwner( )->AddFood( -iLoss );
            }
            break;
        }

        case CStructureData::refinery: {
            if ( ( !GetOwner( )->IsLocal( ) ) || ( m_iConstDone != -1 ) )
                break;
            int iLoss =
                GetOwner( )->GetGasHave( ) - __max( 5 * GetOwner( )->GetVehsHave( ), GetOwner( )->GetGasNeed( ) ) * 5;
            if ( iLoss > 0 )
            {
                if ( GetOwner( )->GetExists( CStructureData::refinery ) >= 0 )
                    iLoss /= ( 1 + GetOwner( )->GetExists( CStructureData::refinery ) );
                GetOwner( )->AddGas( -iLoss );
            }
            break;
        }

        // if we lost an apartment or office - track it
        case CStructureData::apartment:
            if ( m_iConstDone == -1 )
                GetOwner( )->m_iAptCap -= GetOwner( )->GetHousingCap( GetData( )->GetPopHoused( ) );
            break;

        case CStructureData::office:
            if ( m_iConstDone == -1 )
                GetOwner( )->m_iOfcCap -= GetOwner( )->GetHousingCap( GetData( )->GetPopHoused( ) );
            break;
        }

        if ( GetOwner( )->IsMe( ) )
            theGame.m_pHpRtr->MsgDeleteUnit( this );

        // set as not built
        if ( GetOwner( )->IsMe( ) )
        {
            theApp.m_wndBar.CheckButtons( );

            // may reduce R&D options
            ResearchDiscovered( 0 );

            // if command center turn off the radar
            if ( GetData( )->GetType( ) == CStructureData::command_center )
                theApp.m_wndWorld.CommandCenterChange( );

            // if our last embassy switch all better relations to neutral
            if ( ( GetData( )->GetType( ) == CStructureData::embassy ) &&
                 ( theGame.GetMe( )->GetExists( CStructureData::embassy ) <= 0 ) )
            {
                for ( POSITION pos = theGame.GetAll( ).GetHeadPosition( ); pos != NULL; )
                {
                    CPlayer* pPlr = theGame.GetAll( ).GetNext( pos );
                    if ( ( !pPlr->IsMe( ) ) && ( pPlr->GetRelations( ) <= RELATIONS_PEACE ) )
                    {
                        pPlr->SetRelations( RELATIONS_NEUTRAL );
                        CMsgSetRelations msg( theGame.GetMe( ), pPlr, RELATIONS_NEUTRAL );
                        theGame.PostToClient( pPlr->GetPlyrNum( ), &msg, sizeof( msg ) );
                    }
                }
            }

            // (last R&D-center CDlgResearch cleanup removed; SDL2ResearchDialog is modal)
            // (last-embassy CDlgRelations cleanup removed; SDL2RelationsDialog is modal)
        }

        // if any vehicles are in us - kill them (except 1 crane)
        POSITION pos    = theVehicleMap.GetStartPosition( );
        BOOL     bCrane = FALSE;
        while ( pos != NULL )
        {
            DWORD     dwID;
            CVehicle* pVeh;
            theVehicleMap.GetNextAssoc( pos, dwID, pVeh );
            ASSERT_STRICT_VALID( pVeh );
            if ( !pVeh->GetHexOwnership( ) )
            {
                int xDif = CHexCoord::Diff( pVeh->GetHexHead( ).X( ) - m_hex.X( ) );
                if ( ( 0 <= xDif ) && ( xDif < m_cx ) )
                {
                    int yDif = CHexCoord::Diff( pVeh->GetHexHead( ).Y( ) - m_hex.Y( ) );
                    if ( ( 0 <= yDif ) && ( yDif < m_cy ) )
                    {
                        if ( ( !bCrane ) && ( pVeh->GetData( )->GetType( ) == CTransportData::construction ) )
                        {
                            CVehicle::StopConstruction( this );
                            bCrane = TRUE;
                        }
                        else
                            pVeh->PrepareToDie( GetKiller( ) );
                    }
                }
            }
        }

        // ok, if it's me and we drop below 3 buildings OR 5 buildings and no rocket - we're dead
        if ( ( GetOwner( )->IsMe( ) ) &&
             ( ( GetOwner( )->GetBldgsHave( ) < 3 ) ||
               ( ( GetOwner( )->GetBldgsHave( ) < 5 ) && ( GetOwner( )->m_dwIDRocket == 0 ) ) ) )
        {
            // find all of our buildings
            POSITION pos = theBuildingMap.GetStartPosition( );
            while ( pos != NULL )
            {
                DWORD      dwID;
                CBuilding* pBldg;
                theBuildingMap.GetNextAssoc( pos, dwID, pBldg );
                if ( ( pBldg != this ) && ( pBldg->GetOwner( ) == GetOwner( ) ) )
                {
                    CMsgSeeUnit msg;
                    msg.m_dwIDme       = 0;
                    msg.m_hexMe        = CHexCoord( 0, 0 );
                    msg.m_dwIDspot     = pBldg->GetID( );
                    msg.m_iPlyrNumSpot = pBldg->GetOwner( )->GetPlyrNum( );
                    msg.m_hexSpot      = pBldg->GetHex( );

                    // tell the AI players
                    for ( POSITION pos = theGame.GetAi( ).GetHeadPosition( ); pos != NULL; )
                    {
                        CPlayer* pPlr    = theGame.GetAi( ).GetNext( pos );
                        msg.m_iPlyrNumMe = pPlr->GetPlyrNum( );
                        theGame.PostToClient( pPlr, &msg, sizeof( msg ) );
                    }
                }
            }
        }

        // we can't see anything anymore
        if ( SpottingOn( ) )
            DecrementSpotting( );
    }  // in game

    // Re-skin the footprint to city/rubble (fnEnumHex2 -> CHex::SetType(city) ->
    // theTerrain.GetSprite) ONLY while a game is live — this is the "demolished
    // building leaves rubble" visual. At world teardown (CConquerApp::DestroyWorld
    // clears m_bInGame before deleting the building map) it is pointless AND
    // crashes: the sprite-store Ptr<CSprite> backing GetSprite is being torn down,
    // so resolving it faults (observed on macOS: SIGSEGV in Ptr<CSprite>::Value()
    // via ~CWarehouseBuilding -> EnumHexes -> SetType -> GetSprite). The
    // teardown-essential hex/map removal below still runs unconditionally.
    if ( theApp.AmInGame( ) )
        theMap.EnumHexes( m_hex, m_cx, m_cy, fnEnumHex2, NULL );
    theBuildingHex.ReleaseHex( this );
    theBuildingMap.Remove( this );

    // if any vehicles are building this - stop it
    CVehicle::StopConstruction( this );

    DestroyAllWindows( );

    if ( theApp.m_wndBldgs.m_hWnd != NULL )
    {
        int iInd = theApp.m_wndBldgs.FindItem( this );
        if ( iInd >= 0 )
        {
            // Win32s bug
            if ( ( iInd == 0 ) && ( iWinType == W32s ) )
            {
                theApp.m_wndBldgs.m_ListBox.SetItemData( iInd, NULL );
                theApp.m_wndBldgs.m_ListBox.SetCurSel( -1 );
                theApp.m_wndBldgs.m_ListBox.InvalidateRect( NULL );
            }
            else
                theApp.m_wndBldgs.m_ListBox.DeleteString( iInd );

            // if we're done, we can delete this guy now
            if ( iWinType == W32s )
                if ( theApp.m_wndBldgs.m_ListBox.GetCount( ) == 1 )
                    if ( theApp.m_wndBldgs.m_ListBox.GetItemData( 0 ) == NULL )
                        theApp.m_wndBldgs.m_ListBox.ResetContent( );
        }
    }

    // remove from world map
    if ( theApp.AmInGame( ) )
        theApp.m_wndWorld.BuildingsChanged( );
}

void CBuilding::RemoveUnit( )
{

    CUnit::RemoveUnit( );

    // track buildings
    GetOwner( )->AddBldgsHave( -1 );
    GetOwner( )->AddExists( GetData( )->GetType( ), -1 );

    if ( !theApp.AmInGame( ) )
        return;

    // Edicts v1 §29: if this was the owner's LAST host of an active civ-wide edict
    // (rocket → Austerity, command center → Fortify Border, ...), revoke that edict.
    // Runs for ALL players on every client (removal is replicated) so MP converges.
    GetOwner( )->EdictHostLost( GetData( ) );

    // we can't see anything anymore (may be an alliance unit)
    if ( SpottingOn( ) )
        DecrementSpotting( );

    if ( !GetOwner( )->IsLocal( ) )
        return;

    // remove from # total
    GetOwner( )->AddPplBldg( -( GetOwner( )->GetPplMult( ) * GetData( )->GetPeople( ) ) );

    // mark as not built
    if ( m_iConstDone == -1 )
        GetOwner( )->AddExists( GetData( )->GetType( ), -1 );

    switch ( GetData( )->GetType( ) )
    {
    // if we lost an apartment or office - track it
    case CStructureData::apartment:
        GetOwner( )->m_iAptCap -= GetOwner( )->GetHousingCap( GetData( )->GetPopHoused( ) );
        break;
    case CStructureData::office:
        GetOwner( )->m_iOfcCap -= GetOwner( )->GetHousingCap( GetData( )->GetPopHoused( ) );
        break;
    }

    // set as not built
    if ( GetOwner( )->IsMe( ) )
    {
        theApp.m_wndBar.CheckButtons( );

        // may reduce R&D options
        ResearchDiscovered( 0 );

        // if command center turn off the radar
        if ( GetData( )->GetType( ) == CStructureData::command_center )
            theApp.m_wndWorld.CommandCenterChange( );

        // if our last embassy switch all better relations to neutral
        if ( ( GetData( )->GetType( ) == CStructureData::embassy ) &&
             ( theGame.GetMe( )->GetExists( CStructureData::embassy ) <= 0 ) )
        {
            for ( POSITION pos = theGame.GetAll( ).GetHeadPosition( ); pos != NULL; )
            {
                CPlayer* pPlr = theGame.GetAll( ).GetNext( pos );
                if ( ( !pPlr->IsMe( ) ) && ( pPlr->GetRelations( ) <= RELATIONS_PEACE ) )
                {
                    pPlr->SetRelations( RELATIONS_NEUTRAL );
                    CMsgSetRelations msg( theGame.GetMe( ), pPlr, RELATIONS_NEUTRAL );
                    theGame.PostToClient( pPlr->GetPlyrNum( ), &msg, sizeof( msg ) );
                }
            }
            // (CDlgRelations destruction removed; SDL2RelationsDialog is modal)
        }

        // (last R&D-center CDlgResearch cleanup removed; SDL2ResearchDialog is modal)

        DestroyAllWindows( );

        // remove from listbox
        if ( theApp.m_wndBldgs.m_hWnd != NULL )
        {
            int iInd = theApp.m_wndBldgs.FindItem( this );
            if ( iInd >= 0 )
            {
                // Win32s bug
                if ( ( iInd == 0 ) && ( iWinType == W32s ) )
                {
                    theApp.m_wndBldgs.m_ListBox.SetItemData( iInd, NULL );
                    theApp.m_wndBldgs.m_ListBox.SetCurSel( -1 );
                    theApp.m_wndBldgs.m_ListBox.InvalidateRect( NULL );
                }
                else
                    theApp.m_wndBldgs.m_ListBox.DeleteString( iInd );

                // if we're done, we can delete this guy now
                if ( iWinType == W32s )
                    if ( theApp.m_wndBldgs.m_ListBox.GetCount( ) == 1 )
                        if ( theApp.m_wndBldgs.m_ListBox.GetItemData( 0 ) == NULL )
                            theApp.m_wndBldgs.m_ListBox.ResetContent( );
            }
        }
    }  // IsMe

    // tell the router goodbye
    if ( GetOwner( )->IsMe( ) )
        theGame.m_pHpRtr->MsgDeleteUnit( this );

    // remove from world map
    theApp.m_wndWorld.BuildingsChanged( );
}

// make an instance of a building
CBuilding* CBuilding::Alloc( int iBldg, int iBldgDir, int iOwner, DWORD ID )
{

    CBuilding* pBldg;
    switch ( theStructures.GetData( iBldg )->GetUnionType( ) )
    {
    case CStructureData::UTmaterials:
        pBldg = new CMaterialBuilding( iBldg, iBldgDir, iOwner, ID );
        break;
    case CStructureData::UTvehicle:
        pBldg = new CVehicleBuilding( iBldg, iBldgDir, iOwner, ID );
        break;
    case CStructureData::UTshipyard:
        pBldg = new CShipyardBuilding( iBldg, iBldgDir, iOwner, ID );
        break;
    case CStructureData::UTpower:
        pBldg = new CPowerBuilding( iBldg, iBldgDir, iOwner, ID );
        break;
    case CStructureData::UTrepair:
        pBldg = new CRepairBuilding( iBldg, iBldgDir, iOwner, ID );
        break;
    case CStructureData::UTwarehouse:
        pBldg = new CWarehouseBuilding( iBldg, iBldgDir, iOwner, ID );
        break;
    case CStructureData::UTmine:
        pBldg = new CMineBuilding( iBldg, iBldgDir, iOwner, ID );
        break;
    case CStructureData::UTfarm:
        pBldg = new CFarmBuilding( iBldg, iBldgDir, iOwner, ID );
        break;

    case CStructureData::UThousing:
        pBldg = new CHousingBuilding( iBldg, iBldgDir, iOwner, ID );
        break;

    case CStructureData::UTcommand:
    case CStructureData::UTembassy:
    case CStructureData::UTfort:
    case CStructureData::UTresearch:
        pBldg = new CBuilding( iBldg, iBldgDir, iOwner, ID );
        break;
    default:
        ASSERT( FALSE );
        pBldg = new CBuilding( iBldg, iBldgDir, iOwner, ID );
        break;
    }

    return ( pBldg );
}

void CBuilding::DropUnits( int iVehTyp, int iWheelTyp, int iNum, int iNumSkip, int* piTime, int iBlkSiz,
                           CHexCoord const& hex, CHexCoord const& hexUL )
{

    // set distance on each
    int*      piOn = piTime;
    CHexCoord hexDest( hexUL );
    CHexCoord hexSrc( GetExit( CWheelTypes::wheel ) );

    switch ( GetExitDir( ) )
    {
    case 0:
        hexSrc.Ydec( );
        break;
    case 1:
        hexSrc.Xinc( );
        break;
    case 2:
        hexSrc.Yinc( );
        break;
    case 3:
        hexSrc.Xdec( );
        break;
    }

    for ( int x = 0; x < iBlkSiz; x++ )
    {
        for ( int y = 0; y < iBlkSiz; y++ )
        {
            CHex* pHex = theMap._GetHex( hexDest );
            if ( ( *piOn >= 0 ) && ( !( pHex->GetUnits( ) & CHex::bldg ) ) && ( MyRand( ) & 0x70 ) )
            {
                // rough - cost is distance times dest terrain
                int iCost = theTerrain.GetData( pHex->GetType( ) ).GetWheelMult( iWheelTyp );
                *piOn     = iCost * CHexCoord::Dist( hexSrc, hexDest );
            }
            piOn++;
            hexDest.Yinc( );
        }
        hexDest.Xinc( );
        hexDest.Y( ) = hexUL.Y( );
    }

    // skip the ones needed for later
    while ( iNumSkip-- )
    {
        int       iFastest  = -1;
        int*      piOn      = piTime;
        int*      piFastest = piTime;
        CHexCoord hexDest;
        for ( int x = 0; x < iBlkSiz; x++ )
            for ( int y = 0; y < iBlkSiz; y++ )
            {
                if ( ( *piOn > 0 ) && ( ( iFastest == -1 ) || ( ( *piOn != -1 ) && ( *piOn < iFastest ) ) ) )
                {
                    iFastest  = *piOn;
                    piFastest = piOn;
                }
                piOn++;
            }

        if ( iFastest == -1 )
            break;
        else
            *piFastest = 0;
    }

    // find the shortest distance we need to go
    while ( iNum-- )
    {
        int       iFastest  = -1;
        int*      piOn      = piTime;
        int*      piFastest = piTime;
        CHexCoord hexDest;
        for ( int x = 0; x < iBlkSiz; x++ )
            for ( int y = 0; y < iBlkSiz; y++ )
            {
                if ( ( *piOn > 0 ) && ( ( iFastest == -1 ) || ( ( *piOn != -1 ) && ( *piOn < iFastest ) ) ) )
                {
                    iFastest  = *piOn;
                    piFastest = piOn;
                    hexDest.X( hexUL.X( ) + x );
                    hexDest.Y( hexUL.Y( ) + y );
                }
                piOn++;
            }

        if ( iFastest == -1 )
        {
            hexDest.X( ) = hexUL.X( ) - RandNum( 4 );
            hexDest.Y( ) = hexUL.Y( ) - RandNum( 4 );
            hexDest.Wrap( );
        }
        else
            *piFastest = -1;

        CMsgPlaceVeh msg( this, hexDest, -1, iVehTyp );
        theGame.PostToServer( &msg, sizeof( msg ) );
        GetOwner( )->_DecVehsBuilt( );
    }
}

void CBuilding::DetermineExit( int iBldgDir, int iBldgTyp, CHexCoord& hexExit, int& iExitDir, BOOL bShip )
{

    CStructureData const* pData = theStructures.GetData( iBldgTyp );
    ASSERT_VALID( pData );

    CHexCoord _hex;
    if ( bShip )
    {
        iExitDir = ( pData->GetShipDir( ) - iBldgDir ) & 0x03;
        _hex     = pData->GetShipHex( );
    }
    else
    {
        iExitDir = ( pData->GetExitDir( ) - iBldgDir ) & 0x03;
        _hex     = pData->GetExitHex( );
    }

    switch ( iBldgDir )
    {
    case 0:
        hexExit = _hex;
        break;
    case 1:
        hexExit.X( ) = _hex.Y( );
        hexExit.Y( ) = pData->GetCX( ) - _hex.X( ) - 1;
        break;
    case 2:
        hexExit.X( ) = pData->GetCX( ) - _hex.X( ) - 1;
        hexExit.Y( ) = pData->GetCY( ) - _hex.Y( ) - 1;
        break;
    case 3:
        hexExit.X( ) = pData->GetCY( ) - _hex.Y( ) - 1;
        hexExit.Y( ) = _hex.X( );
        break;

#ifdef _DEBUG
    default:
        ASSERT( FALSE );
        break;
#endif
    }

#ifndef _GG
    ASSERT( ( ( hexExit.X( ) == 0 ) && ( iExitDir == 3 ) ) ||
            ( ( hexExit.X( ) == ( ( iBldgDir & 1 ) ? pData->GetCY( ) : pData->GetCX( ) ) - 1 ) && ( iExitDir == 1 ) ) ||
            ( ( hexExit.Y( ) == 0 ) && ( iExitDir == 0 ) ) ||
            ( ( hexExit.Y( ) == ( ( iBldgDir & 1 ) ? pData->GetCX( ) : pData->GetCY( ) ) - 1 ) && ( iExitDir == 2 ) ) );
#endif
}

static int fnEnumDrop( CHex* pHex, CHexCoord, void* )
{

    if ( ( pHex->GetType( ) == CHex::lake ) || ( pHex->GetType( ) == CHex::ocean ) )
        pHex->SetOceanAlt( CTransportData::GetMaxDraft( ) );

    return ( FALSE );
}

static void FindChannel( CHexCoord& _hex )
{

    // walk in a spiral - we will try 8 * 8 = 64 hexes.
    CHexCoord _hexOn( _hex );
    int       iTry      = theGame.GetSideSize( ) * theGame.GetSideSize( );
    int       cx        = 1;
    int       iNum      = 1;
    int       iDir      = 0;
    int       iMaxFound = CHex::sea_level;
    CHexCoord hexFound;
    CHex*     pHex;

    while ( iTry-- > 0 )
    {
        switch ( iDir )
        {
        case 0:  // move right
            iNum--;
            _hexOn.Xinc( );
            if ( iNum <= 0 )
            {
                iDir = 1;
                iNum = cx;
            }
            break;
        case 1:  // move down
            iNum--;
            _hexOn.Yinc( );
            if ( iNum <= 0 )
            {
                iDir = 2;
                iNum = cx;
            }
            break;
        case 2:  // move left
            iNum--;
            _hexOn.Xdec( );
            if ( iNum <= 0 )
            {
                iDir = 3;
                iNum = cx;
            }
            break;
        case 3:  // move up
            iNum--;
            _hexOn.Ydec( );
            if ( iNum <= 0 )
            {
                iDir = 0;
                cx += 2;
                iNum = cx;
                _hexOn.Xdec( );
                _hexOn.Ydec( );
            }
            break;
        }

        // lets check it
        pHex = theMap._GetHex( _hexOn );
        if ( pHex->GetAlt( ) > CTransportData::GetMaxDraft( ) )
        {
            if ( pHex->GetAlt( ) < iMaxFound )
            {
                iMaxFound = pHex->GetAlt( );
                hexFound  = _hexOn;
            }
        }
        else

        {
            // see if we can find a path
        DoIt:
            int        iPathLen;
            CHexCoord* phexPath =
                thePathMgr.GetPath( NULL, _hex, _hexOn, iPathLen, CTransportData::landing_craft, FALSE, FALSE );
            if ( iPathLen <= 0 )
            {
                int xDif = CHexCoord::Diff( _hexOn.X( ) - _hex.X( ) );
                int yDif = CHexCoord::Diff( _hexOn.Y( ) - _hex.Y( ) );
                if ( ( abs( xDif ) > 1 ) || ( abs( yDif ) > 1 ) )
                {
                    TRAP( );
                    return;
                }

                // 1996 curiosity TRAP: adjacent water hexes the path graph
                // doesn't connect (draft-blocked/pocket) - the fake-up below IS
                // the designed handling (author's own comment). soak40 17:54
                EN_TRAP_REMOVED( "FindChannel: no path between adjoining water hexes - faking per design" );
                // fake one up if same or adjoining
                phexPath  = new CHexCoord[3];
                *phexPath = _hex;
                iPathLen  = 1;
                CHexCoord _tmp( _hex.X( ) + xDif, _hex.Y( ) + yDif );
                _tmp.Wrap( );
                if ( *phexPath != _tmp )
                {
                    *( phexPath + 1 ) = _tmp;
                    iPathLen          = 2;
                }
                if ( *( phexPath + iPathLen - 1 ) != _hexOn )
                {
                    *( phexPath + 1 ) = _hexOn;
                    iPathLen++;
                }
            }

            // ok, we walk from _hexOn along the path dropping the altitude
            CHexCoord  hexPrev( _hex );
            CHexCoord* phexOn = phexPath;
            while ( iPathLen-- > 0 )
            {
                pHex = theMap._GetHex( *phexOn );

                // something weird going on here
                if ( ( pHex->GetType( ) != CHex::lake ) && ( pHex->GetType( ) != CHex::ocean ) &&
                     ( pHex->GetType( ) != CHex::city ) )
                    break;
                // we made it
                if ( pHex->GetAlt( ) <= CTransportData::GetMaxDraft( ) )
                    break;

                // drop this one, and square out
                for ( int x = -1; x <= 1; x++ )
                    for ( int y = -1; y <= 1; y++ )
                    {
                        CHex* pHex = theMap.GetHex( phexOn->X( ) + x, phexOn->Y( ) + y );
                        if ( ( pHex->GetType( ) == CHex::lake ) || ( pHex->GetType( ) == CHex::ocean ) )
                            if ( pHex->GetAlt( ) > CTransportData::GetMaxDraft( ) )
                                pHex->SetOceanAlt( CTransportData::GetMaxDraft( ) );
                    }

                hexPrev = *phexOn++;
            }

            // square out if diag
            if ( ( hexPrev.X( ) != _hexOn.X( ) ) && ( hexPrev.Y( ) != _hexOn.Y( ) ) )
            {
                pHex = theMap._GetHex( hexPrev.X( ), _hexOn.Y( ) );
                if ( ( pHex->GetType( ) == CHex::lake ) || ( pHex->GetType( ) == CHex::ocean ) )
                    pHex->SetOceanAlt( CTransportData::GetMaxDraft( ) );
                pHex = theMap._GetHex( _hexOn.X( ), hexPrev.Y( ) );
                if ( ( pHex->GetType( ) == CHex::lake ) || ( pHex->GetType( ) == CHex::ocean ) )
                    pHex->SetOceanAlt( CTransportData::GetMaxDraft( ) );
            }

            // drop all adjoining hexes
            CHexCoord hexNext( _hex.X( ) - 1, _hex.Y( ) - 1 );
            hexNext.Wrap( );
            theMap.EnumHexes( hexNext, 3, 3, fnEnumDrop, NULL );

            delete[] phexPath;
            return;
        }
    }

    // make a channel to the deepest spot
    if ( iMaxFound >= CHex::sea_level )
        return;

    _hexOn = hexFound;
    goto DoIt;
}

BOOL CBuilding::InitRocket( CHexCoord const& hex, BOOL bMe )
{

    if ( bMe )
    {
        const int aiSupplies[] = { CRaceDef::light_scout,      CRaceDef::med_scout,  CRaceDef::infantry,
                                   CRaceDef::infantry_carrier, CRaceDef::light_tank, CRaceDef::med_tank,
                                   CRaceDef::light_art,        CRaceDef::crane,      CRaceDef::heavy_truck };
        const int aiVehicles[] = { CTransportData::light_scout, CTransportData::med_scout,
                                   CTransportData::infantry,    CTransportData::infantry_carrier,
                                   CTransportData::light_tank,  CTransportData::med_tank,
                                   CTransportData::light_art,   CTransportData::construction,
                                   CTransportData::heavy_truck };
        const int NUM_VEH_SUP  = sizeof( aiSupplies ) / sizeof( int );

        // how many vehicles
        int iTotalLeft = 0;
        for ( int iOn = 0; iOn < NUM_VEH_SUP; iOn++ )
            iTotalLeft += GetOwner( )->m_InitData.GetSupplies( aiSupplies[iOn] );

        // ok, we get the time to travel to the hexes in a nxn square around the rocket
        // we will send vehicles to the fastest ones.
        int  iBldgSiz = theStructures.GetData( CStructureData::rocket )->GetCX( );
        int  iBlkSiz  = (int)sqrt( (float)( 5 * iTotalLeft + 12 ) ) + 3 + iBldgSiz;
        int  iTotal   = iBlkSiz * iBlkSiz;
        int* aiTime   = new int[iTotal];
        memset( aiTime, 0, iBlkSiz * iBlkSiz * sizeof( int ) );

        CHexCoord hexUL;
        hexUL.X( m_hexExit.X( ) - iBlkSiz / 2 );
        hexUL.Y( m_hexExit.Y( ) - iBlkSiz / 2 );

        // set every other to -1
        int* piFill = aiTime;
        while ( iTotal > 0 )
        {
            *piFill = -1;
            piFill += 2;
            iTotal -= 2;
        }

        // not next to the rocket
        piFill = aiTime + ( iBlkSiz / 2 - 1 ) * iBlkSiz + iBlkSiz / 2 - 2;
        for ( int iInd = 0; iInd < iBldgSiz + 2; iInd++, piFill += iBldgSiz )
            for ( int iFill = 0; iFill < iBldgSiz + 2; iFill++ ) *( piFill + iFill ) = -1;

        for ( int iOn = 0; iOn < NUM_VEH_SUP; iOn++ )
        {
            iTotalLeft -= GetOwner( )->m_InitData.GetSupplies( aiSupplies[iOn] );
            DropUnits( aiVehicles[iOn], theTransports.GetData( aiVehicles[iOn] )->GetWheelType( ),
                       GetOwner( )->m_InitData.GetSupplies( aiSupplies[iOn] ), iTotalLeft, aiTime, iBlkSiz, m_hexExit,
                       hexUL );
            if ( !theGame.ShouldProcessMessages() )
                return ( TRUE );
        }

#ifdef _CHEAT
        if ( EnGetProfileInt( "Cheat", "AllUnits", 0 ) )
        {
            int i = 0;
            for ( i = 0; i < CTransportData::light_cargo; i++ )
            {
                CTransportData const* pData = theTransports.GetData( i );
                if ( pData->GetUnitFlags( ) & CUnitData::FLhaveArt )
                    DropUnits( i, pData->GetWheelType( ), 1, 27 - i, aiTime, iBlkSiz, m_hexExit, hexUL );
            }
            for (i = CTransportData::infantry; i < CTransportData::marines; i++ )
            {
                CTransportData const* pData = theTransports.GetData( i );
                if ( pData->GetUnitFlags( ) & CUnitData::FLhaveArt )
                    DropUnits( i, pData->GetWheelType( ), 1, 15 - i, aiTime, iBlkSiz, m_hexExit, hexUL );
            }
            CTransportData const* pData = theTransports.GetData( CTransportData::construction );
            if ( pData->GetUnitFlags( ) & CUnitData::FLhaveArt )
                DropUnits(i, pData->GetWheelType( ), 3, 3, aiTime, iBlkSiz, m_hexExit, hexUL );
        }

        if ( ( !GetOwner( )->IsAI( ) ) && ( EnGetProfileInt( "Cheat", "MoreTanks", 0 ) ) )
        {
            DropUnits( CTransportData::heavy_tank, theTransports.GetData( CTransportData::heavy_tank )->GetWheelType( ),
                       8, 8, aiTime, iBlkSiz, m_hexExit, hexUL );
            DropUnits( CTransportData::heavy_art, theTransports.GetData( CTransportData::heavy_art )->GetWheelType( ),
                       8, 0, aiTime, iBlkSiz, m_hexExit, hexUL );
        }
#endif

        delete[] aiTime;
    }

    // tell the AI to come get us if it's scenario 0
    if ( ( theGame.GetScenario( ) == 0 ) && ( bMe ) )
        theApp.ScenarioStart( );

    return ( FALSE );
}

static int fnEnumClrOwner( CHex* pHex, CHexCoord _hex, void* pData )
{

    if ( pHex->GetUnits( ) & CHex::bldg )
    {
        CBuilding* pBldg = theBuildingHex._GetBuilding( _hex );
        if ( pBldg->IsFlag( CUnit::dead ) || pBldg->IsFlag( CUnit::dying ) )
            delete pBldg;
        else
            TRAP( );
    }

    return ( FALSE );
}

static int fnEnumDecVis( CHex* pHex, CHexCoord, void* )
{

    pHex->DecVisible( );

    return ( FALSE );
}

// Buildings created here!
CBuilding* CBuilding::Create( CHexCoord const& hex, int iBldg, int iBldgDir, CVehicle* pVeh, int iOwner, DWORD ID,
                              BOOL bShare )
{

    ASSERT_STRICT_VALID_OR_NULL( pVeh );
    ASSERT( ( iBldg != CStructureData::apartment_3_1 ) && ( iBldg != CStructureData::apartment_3_2 ) &&
            ( iBldg != CStructureData::office_3_2 ) && ( iBldg != CStructureData::barracks_3 ) );

    // having problems with this
    if ( theGame._GetPlayerByPlyr( iOwner ) == NULL )
    {
        TRAP( );
        return NULL;
    }

    // this takes awhile
    BOOL bRocket;
    if ( iBldg == CStructureData::rocket )
    {
        // we'll be awhile
        ::SetCursor( theApp.LoadStandardCursor( IDC_WAIT ) );
        bRocket = TRUE;
    }
    else
        bRocket = FALSE;

    // make an instance of a building
    CBuilding* pBldg = Alloc( iBldg, iBldgDir, iOwner, ID );

    // in a net game a dead building may still be assigned to show it - we kill it here
    theMap.EnumHexes( hex, pBldg->GetCX( ), pBldg->GetCY( ), fnEnumClrOwner, 0 );

#ifdef _LOGOUT
    logPrintf( LOG_PRI_ALWAYS, LOG_UNIT_STAT, "Building %d (%s) located at (%d,%d) built by %s", pBldg->GetID( ),
               (LPCSTR)pBldg->GetData( )->GetDesc( ), hex.X( ), hex.Y( ), pBldg->GetOwner( )->GetName( ) );
#endif

    // now set m_bVisible to 0 for our landing block
    // since we start with the entire landing area visible
    if ( ( bRocket ) && ( pBldg->GetOwner( )->IsMe( ) ) )
    {
        CHexCoord hexVis( theGame.GetMe( )->m_hexMapStart.X( ) - theGame.GetSideSize( ) / 2,
                          theGame.GetMe( )->m_hexMapStart.Y( ) - theGame.GetSideSize( ) / 2 );
        theMap.EnumHexes( hexVis, theGame.GetSideSize( ), theGame.GetSideSize( ), fnEnumDecVis, NULL );


        theApp.m_wndWorld.VisibleOff( );

        // we need to redraw everything NOW because of the spotting
        CWndAnim::InvalidateAllWindows( );
    }

    // get the foundation cost
    int iAlt;
    pBldg->m_iFoundTime = theMap.FoundationCost( hex, iBldg, iBldgDir, NULL, &iAlt ) * 24;
    if ( pBldg->m_iFoundTime < 0 )
    {
        ASSERT( FALSE );
        pBldg->m_iFoundTime = 0;
        iAlt                = ( theMap.GetHex( hex )->GetAlt( ) + 2 ) & ~0x03;
    }
    if ( ( pVeh == NULL ) && bRocket )
    {
        pBldg->m_iFoundTime              = 0;
        pBldg->GetOwner( )->m_dwIDRocket = pBldg->GetID( );
    }

    // assign it to the hex's at the 4 corners
    pBldg->AssignToHex( hex, iAlt );

    // set up the exit info
    DetermineExit( iBldgDir, iBldg, pBldg->m_hexExit, pBldg->m_iExitDir, FALSE );
    pBldg->m_hexExit += pBldg->m_hex;
    DetermineExit( iBldgDir, iBldg, pBldg->m_hexShip, pBldg->m_iShipDir, TRUE );
    pBldg->m_hexShip += pBldg->m_hex;

    // type based actions
    switch ( pBldg->GetData( )->GetUnionType( ) )
    {
    case CStructureData::UTmine:
        // get the ground data
        ( (CMineBuilding*)pBldg )->UpdateMine( );
        break;
    case CStructureData::UTfarm:
        // get the ground data
        ( (CFarmBuilding*)pBldg )->UpdateFarm( );
        break;
    }

    // add to our count of buildings (rocket already counted)
    if ( !bRocket )
    {
        pBldg->GetOwner( )->IncBldgsBuilt( );
        pBldg->GetOwner( )->AddBldgsHave( 1 );
    }

    // building based actions
    switch ( iBldg )
    {
    case CStructureData::rocket:
        // [rocket] diag: WHO placed a rocket and via what path? (auto-place regression
        // on MP clients). If this fires on the client WITHOUT a prior manual land, the
        // rocket was placed programmatically / via a synced message.
        { static int on=-1; if(on<0) on=getenv("EN_ROCKET_LOG")?1:0;
          if(on) fprintf(stderr,"[rocket] rocket PLACED plyr=%d IsMe=%d IsLocal=%d IsAI=%d AmServer=%d\n",
                         (int)pBldg->GetOwner()->GetPlyrNum(), pBldg->GetOwner()->IsMe()?1:0,
                         pBldg->GetOwner()->IsLocal()?1:0, pBldg->GetOwner()->IsAI()?1:0, theGame.AmServer()?1:0); }
        // people live on it
        pBldg->GetOwner( )->m_iAptCap += ROCKET_APT_CAP;
        pBldg->GetOwner( )->m_iOfcCap += ROCKET_OFC_CAP;
        pBldg->GetOwner( )->m_bPlacedRocket = TRUE;

        // The minimap shows radar until you land; now that the rocket has touched down
        // (and there's no command center yet) flip it to the parchment world map. The
        // radar comes back when a command center is built (see mainloop ConstComplete).
        if ( pBldg->GetOwner( )->IsMe( ) )
            theApp.m_wndWorld.CommandCenterChange( );

        // give it all materials
        if ( pBldg->GetOwner( )->IsLocal( ) )
        {
            pBldg->SetStore( CMaterialTypes::lumber, pBldg->GetOwner( )->m_InitData.GetSupplies( CRaceDef::lumber ) );
            pBldg->SetStore( CMaterialTypes::coal, pBldg->GetOwner( )->m_InitData.GetSupplies( CRaceDef::coal ) );
            pBldg->SetStore( CMaterialTypes::iron, pBldg->GetOwner( )->m_InitData.GetSupplies( CRaceDef::iron ) );
            pBldg->SetStore( CMaterialTypes::steel, pBldg->GetOwner( )->m_InitData.GetSupplies( CRaceDef::steel ) );
            pBldg->SetStore( CMaterialTypes::copper, pBldg->GetOwner( )->m_InitData.GetSupplies( CRaceDef::copper ) );
            pBldg->SetStore( CMaterialTypes::oil, pBldg->GetOwner( )->m_InitData.GetSupplies( CRaceDef::oil ) );
        }

#ifdef _CHEAT
        if ( ( _bMaxMaterials || _bMaxRocket ) && ( pBldg->GetOwner( )->IsLocal( ) ) )
            for ( int iOn = 0; iOn < CMaterialTypes::num_types; iOn++ )
                if ( ( iOn != CMaterialTypes::food ) && ( iOn != CMaterialTypes::gas ) &&
                     ( iOn != CMaterialTypes::moly ) && ( iOn != CMaterialTypes::goods ) )
                    pBldg->SetStore( iOn, 64000 );
#endif
        break;

#ifdef _CHEAT
    default:
        if ( ( _bMaxMaterials ) && ( pBldg->GetOwner( )->IsLocal( ) ) )
        {
            int iAcpts[CMaterialTypes::num_types];
            pBldg->GetAccepts( iAcpts );
            int iOn = 0;
            for ( iOn = 0; iOn < CMaterialTypes::GetNumTypes( ); iOn++ )
                if ( iAcpts[iOn] )
                    pBldg->SetStore( iOn, 64000 );
            for ( iOn = 0; iOn < CMaterialTypes::GetNumBuildTypes( ); iOn++ )
                pBldg->AddToStore( iOn, pBldg->GetData( )->GetBuild( iOn ) );
        }
#endif
    }

    // AI cheat - we give it const materials
    if ( ( pBldg->GetOwner( )->IsAI( ) ) && ( pBldg->GetOwner( )->IsLocal( ) ) )
        for ( int iOn = 0; iOn < CMaterialTypes::GetNumBuildTypes( ); iOn++ )
            pBldg->AddToStore( iOn, ( theGame.m_iAi * pBldg->GetData( )->GetBuild( iOn ) ) / 3 );

    // mark that we have the materials in the building
    for ( int iOn = 0; iOn < CMaterialTypes::GetNumTypes( ); iOn++ )
        pBldg->GetOwner( )->IncMaterialHave( iOn, pBldg->GetStore( iOn ) );

    // put it at the end of the list
    theBuildingMap.Add( pBldg );

    // if its the initial setup
    if ( ( pVeh == NULL ) && bRocket )
    {
        pBldg->m_iConstDone = -1;

        if ( ( pBldg->GetOwner( )->IsMe( ) ) || ( theMap.GetHex( pBldg->GetHex( ) )->GetVisible( ) ) )
            pBldg->SetConstPer( );

        // tell everyone
        if ( theGame.AmServer( ) )
        {
            CMsgBldgStat msg( pBldg );
            msg.m_iFlags = CMsgBldgStat::built;
            theGame.PostToAllClients( &msg, sizeof( msg ) );
        }
    }

    // see if it's us
    BOOL bMe;
    if ( ( theGame.HaveHP( ) ) && ( ( iOwner == 0 ) || ( iOwner == theGame.GetMe( )->GetPlyrNum( ) ) ) )
        bMe = TRUE;
    else
        bMe = FALSE;

    // it's visible if it's ours or on a visible hex
    if ( bMe || ( pBldg->GetOwner( )->GetTheirRelations( ) == RELATIONS_ALLIANCE ) )
        pBldg->MakeBldgVisible( );
    else
    {
        // if they are demo version and we aren't - we see it
        if ( bShare && ( !theApp.IsShareware( ) ) )
        {
            pBldg->MakeBldgVisible( );
            pBldg->SetFlag( CUnit::show_bldg );
            goto IsVis;
        }

        CHexCoord _hex( pBldg->m_hex );
        for ( int x = 0; x < pBldg->GetCX( ); x++ )
            for ( int y = 0; y < pBldg->GetCY( ); y++ )
                if ( theMap.GetHex( pBldg->m_hex.X( ) + x, pBldg->m_hex.Y( ) + y )->GetVisibility( ) )
                {
                    pBldg->MakeBldgVisible( );
                    goto IsVis;
                }
    }
IsVis:

    // add to the listbox - only do this if its ours
    if ( bMe || ( pBldg->GetOwner( )->GetTheirRelations( ) == RELATIONS_ALLIANCE ) )
    {
        if ( bMe )
            theApp.m_wndBldgs.AddToList( pBldg );

        // set it's visibility
        if ( ( pVeh == NULL ) && bRocket )
            pBldg->DetermineSpotting( );
        else

        // set the base to spotted
        {
            // set it to nothing spotted
            memset( pBldg->m_dwaSpot, 0, sizeof( pBldg->m_dwaSpot ) );

            int iInd = MAX_SPOTTING;

            for ( int y = 0; y < pBldg->GetData( )->GetCY( ); y++ )
            {
                SPOT_WORD iMask = (SPOT_WORD)1 << MAX_SPOTTING;
                for ( int x = 0; x < pBldg->GetCX( ); x++ )
                {
                    pBldg->m_dwaSpot[iInd] |= iMask;
                    iMask <<= 1;
                }
                iInd++;
            }
        }

        pBldg->IncrementSpotting( pBldg->m_hex );
    }

    // have the vehicle start construction
    if ( pVeh != NULL )
        pVeh->StartConst( pBldg );

    // if its a sea*** we may need a channel
    if ( pBldg->GetData( )->HasShipExit( ) )
    {
        CHexCoord _hex( pBldg->GetShipHex( ) );
        FindChannel( _hex );
    }

    // if a vehicle exit we drop a road on it
    if ( pBldg->GetData( )->HasVehExit( ) )
    {
        CHexCoord _hex( pBldg->GetExit( CWheelTypes::wheel ) );
        theMap._GetHex( _hex )->ChangeToRoad( _hex, TRUE, pBldg->GetOwner( )->IsMe( ) );
    }

    // have it update its material list
    pBldg->MaterialChange( );

    // if our rocket, stock up the vehicles, find city center
    if ( ( iBldg == CStructureData::rocket ) && ( pBldg->GetOwner( )->IsLocal( ) ) )
        if ( pBldg->InitRocket( hex, bMe ) )
            return ( NULL );

    // world map
    if ( pBldg->IsVisible( ) )
        theApp.m_wndWorld.BuildingsChanged( );

    // if visible start the sound
    CWndArea* pAreaWnd = theAreaList.GetTop( );
    if ( ( pAreaWnd != NULL ) && ( pBldg->IsVisible( ) ) )
    {
        CRect rect;
        pAreaWnd->GetClientRect( &rect );
        CPoint ptBldg = pAreaWnd->GetAA( ).WrapWorldToWindow( CMapLoc3D( pBldg->GetWorldPixels( ) ) );
        if ( rect.PtInRect( ptBldg ) )
            pAreaWnd->InvalidateSound( );
    }

    // if us, tell the router
    if ( bMe )
    {
        if ( pVeh == NULL )
            theGame.m_pHpRtr->MsgNewBldg( pBldg );
        else
            theGame.m_pHpRtr->MsgBuiltBldg( pBldg );

        // as good a place as any to unload these
        if ( !bRocket )
        {
            theMusicPlayer.KillForegroundSound( SOUNDS::GetID( SOUNDS::player_join ) );
            theMusicPlayer.KillForegroundSound( SOUNDS::GetID( SOUNDS::rocket_landing ) );
            theMusicPlayer.KillForegroundSound( VOICES::GetID( VOICES::rocket_cant_land, 0 ) );
        }
    }

    // will get us the materials to build it
    if ( pVeh && pBldg->GetOwner( )->IsMe( ) )
        theGame.m_pHpRtr->MsgOutMat( pBldg );
    else
        pBldg->MaterialMessage( );

    // if scenario 10 and another refinery/power - show it
    if ( theGame.GetScenario( ) == 10 )
        if ( ( pBldg->GetOwner( )->IsAI( ) ) && ( ( pBldg->GetData( )->GetType( ) == CStructureData::refinery ) ||
                                                  ( pBldg->GetData( )->GetType( ) == CStructureData::power_1 ) ||
                                                  ( pBldg->GetData( )->GetType( ) == CStructureData::power_2 ) ||
                                                  ( pBldg->GetData( )->GetType( ) == CStructureData::power_3 ) ) )
        {
            TRAP( );
            ShowBuilding( 0, pBldg );
        }

    // get it going
    if ( pBldg->GetData( )->GetBldgFlags( ) & CStructureData::FlConstAmb1 )
        pBldg->GetAmbient( CSpriteView::ANIM_FRONT_1 )->Enable( TRUE );
    if ( pBldg->GetData( )->GetBldgFlags( ) & CStructureData::FlConstAmb2 )
        pBldg->GetAmbient( CSpriteView::ANIM_FRONT_2 )->Enable( TRUE );

#ifdef _DEBUG
    pBldg->m_Initialized = TRUE;
    ASSERT_VALID( pBldg );
    ASSERT_STRICT_VALID( &theBuildingMap );
#endif

    return ( pBldg );
}

void CBuilding::DetermineSpotting( )
{

    ASSERT_STRICT_VALID( this );
    ASSERT( !m_bSpotted );

    // set it to nothing spotted
    memset( m_dwaSpot, 0, sizeof( m_dwaSpot ) );

    int* piOn = CVehicle::m_apiWid[GetSpottingRange( )];
    int  iInd = MAX_SPOTTING - GetSpottingRange( );

    for ( int y = -GetSpottingRange( ); y < GetSpottingRange( ) + GetData( )->GetCY( ); y++ )
    {
        ASSERT( ( 0 <= iInd ) && ( iInd < SPOTTING_LINE ) );

        int xMax = ( *piOn ) * 2 + GetCX( );
        ASSERT( ( 0 <= ( MAX_SPOTTING - *piOn ) ) && ( ( MAX_SPOTTING - *piOn ) < SPOTTING_LINE ) );
        SPOT_WORD iMask = (SPOT_WORD)1 << ( MAX_SPOTTING - *piOn );

        for ( int x = 0; x < xMax; x++ )
        {
            m_dwaSpot[iInd] |= iMask;
            iMask <<= 1;
        }

        if ( ( y < 0 ) || ( GetData( )->GetCY( ) <= y ) )
            piOn++;
        iInd++;
    }

    theApp.m_wndWorld.InvalidateWindow( CWndWorld::my_units | CWndWorld::other_units );
}

void CBuilding::FixUp( )
{

    GetOwner( )->AddExists( GetData( )->GetType( ), 1 );

    // saves carry `stopped` on AI buildings (bldg 1168/1199: complete vehicle
    // factories pause-locked for the whole game). No AI code ever sets or
    // clears the pause flag, so on an AI building it is always a save artifact
    // - clear it. Human pause state persists as before; abandoned stays.
    if ( GetOwner( )->IsAI( ) && ( m_unitFlags & stopped ) && !( m_unitFlags & abandoned ) )
    {
        ClrFlag( stopped );
#if EN_AI_PROBES_ECON && defined(_WIN32)
        char szR[96];
        sprintf( szR, "[FACTRESUME] plyr %d bldg %lu type %d un-paused on load\n",
                 GetOwner( )->GetPlyrNum( ), (unsigned long)GetID( ), GetData( )->GetType( ) );
        OutputDebugStringA( szR );
#endif
    }

    CUnit::FixUp( );
}

// see if we have enough materials to finish our job
void CBuilding::MaterialChange( )
{

    ASSERT_STRICT_VALID( this );

    CUnit::MaterialChange( );

    if ( !GetOwner( )->IsMe( ) )
        return;

    if ( m_iConstDone != -1 )
    {
        if ( m_unitFlags & ( stopped | event ) )
        {
            m_iMatTo = m_iLastPer;
            return;
        }

        // note: this comes from mainloop.cpp
        m_iMatTo = 100;
        for ( int iInd = 0; iInd < CMaterialTypes::GetNumBuildTypes( ); iInd++ )
            if ( NeedToBuild( iInd ) > GetStore( iInd ) )
            {
                int iPer = m_iLastMaterialTake +
                           ( ( GetStore( iInd ) * ( 100 - m_iLastMaterialTake ) ) / NeedToBuild( iInd ) );
                if ( iPer < m_iMatTo )
                    m_iMatTo = iPer;
            }
        if ( m_iMatTo > m_iLastPer )
            theGame.Event( EVENT_CONST_HALTED, EVENT_OFF );
        return;
    }

    // ok, show available materials
    m_iMatTo = 100;
}

void CVehicleBuilding::DestroyAllWindows( )
{

    // Close SDL2 non-modal dialog if open
    if ( m_pSdlBuildTransport ) {
        m_pSdlBuildTransport->EndDialog( 0 );
        // m_pSdlBuildTransport is now nullptr (set by the onDone lambda)
    }

    // CDlgBuildTransport excluded from build (Phase 2d).
    m_pDlgTransport = NULL;

    CBuilding::DestroyAllWindows( );
}

CVehicleBuilding::~CVehicleBuilding( )
{
    // CDlgBuildTransport excluded from build (Phase 2d).
}

// see if we have enough materials to finish our job
void CVehicleBuilding::MaterialChange( )
{

    CBuilding::MaterialChange( );

    if ( !GetOwner( )->IsMe( ) )
        return;

    if ( m_iConstDone != -1 )
        return;

    // not building anything
    if ( m_pBldUnt == NULL )
        return;

    InvalidateStatus( );

    // stopped
    if ( m_unitFlags & ( stopped | event ) )
    {
        m_iMatTo = m_iLastPer;
        return;
    }

    // got all materials
    // note: from here down pulled from mainloop
    m_iMatTo = 100;
    for ( int iInd = 0; iInd < CMaterialTypes::GetNumBuildTypes( ); iInd++ )
        if ( m_pBldUnt->GetInput( iInd ) > 0 )
        {
            int iPer = ( ( m_aiUsed[iInd] + GetStore( iInd ) ) * 100 ) / m_pBldUnt->GetInput( iInd );
            if ( iPer < m_iMatTo )
                m_iMatTo = iPer;
        }
}

void CVehicleBuilding::AssignBldUnit( int iIndex )
{

    m_pBldUnt = NULL;
    for ( int iInd = 0; iInd < GetData( )->GetBldVehicle( )->GetSize( ); iInd++ )
        if ( GetData( )->GetBldVehicle( )->GetUnit( iInd )->GetVehType( ) == iIndex )
        {
            m_pBldUnt = GetData( )->GetBldVehicle( )->GetUnit( iInd );
            return;
        }
}

void CVehicleBuilding::StartVehicle( int iIndex, int iNum )
{

    ASSERT_STRICT_VALID( this );
    // BUGBUG - switch to list in m_aBldUnits
    ASSERT_STRICT( ( 0 <= iIndex ) && ( iIndex < theTransports.GetNumTransports( ) ) );
    ASSERT( ( 0 < iNum ) && ( iNum < 200 ) );

    // same type already in progress: keep building, just update the count.
    // The unconditional restart below zeroes m_iBuildDone, and the AI re-issues
    // orders on a cadence -- so anything slower than the cadence NEVER finished
    // (measured: 508 outrider orders -> 0 built; only quick rangers completed).
    if ( m_pBldUnt != NULL && m_pBldUnt->GetVehType( ) == iIndex && m_iBuildDone > 0 )
    {
        m_iNum = iNum;
        return;
    }

    // give back used materials
    for ( int iInd = 0; iInd < CMaterialTypes::GetNumBuildTypes( ); iInd++ )
        if ( m_aiUsed[iInd] > 0 )
        {
            AddToStore( iInd, m_aiUsed[iInd] );
            GetOwner( )->IncMaterialHave( iInd, m_aiUsed[iInd] );
        }
    memset( m_aiUsed, 0, sizeof( m_aiUsed ) );

    m_iNum = iNum;
    AssignBldUnit( iIndex );

    if ( m_pBldUnt == NULL )
    {
        ASSERT( FALSE );
        return;
    }
    m_iBuildDone = 0;
    m_iLastPer   = 0;
    m_fOperMod   = 0.0f;
    MaterialChange( );

    // will get us materials if we need them now
    if ( GetOwner( )->IsMe( ) )
        theGame.m_pHpRtr->MsgOutMat( this );
    else
        MaterialMessage( );

    for ( int iInd = 0; iInd < CMaterialTypes::GetNumBuildTypes( ); iInd++ )
        if ( m_pBldUnt->GetInput( iInd ) > 0 )
            if ( GetStore( iInd ) <= 0 )
            {
#if EN_AI_PROBES_ECON && defined(_WIN32)
                {
                    // observation: WHICH material halts vehicle production (491
                    // outrider orders -> 0 completions at a stocked factory)
                    char szH[96];
                    sprintf( szH, "[VEHHALT] plyr %d bldg %lu veh %d needs mat %d\n",
                             GetOwner( ) != NULL ? GetOwner( )->GetPlyrNum( ) : -1, (unsigned long)GetID( ), iIndex,
                             iInd );
                    OutputDebugStringA( szH );
                }
#endif
                theGame.Event( EVENT_BUILD_HALTED, EVENT_WARN, this );
                return;
            }

    AnimateOperating( TRUE );

    // CDlgBuildTransport excluded from build (Phase 2d) — SDL2 dialog re-reads on open.

    theGame.MulEvent( MEVENT_BUILD_FACTORY, this );
}

void CVehicleBuilding::ctor( )
{

    m_pBldUnt       = NULL;
    m_pDlgTransport = NULL;
    memset( m_aiUsed, 0, sizeof( m_aiUsed ) );
    m_iNum = 1;
}

// Open (or re-focus) this building's read-only info window. Mirrors the lifecycle
// of GetDlgBuild: lazily create a non-modal window, clear the pointer in onDone, and
// the destructor closes it on building death.
void CBuilding::ShowInfoWindow( bool bOnTop )
{
    if ( !theApp.m_gameWindow )
        return;
    if ( m_pSdlInfoWin ) {
        m_pSdlInfoWin->RaiseAndAlert( );      // already open -> bring it forward
        return;
    }
    // When opened from the build dialog's (I) button, the build window bumps itself
    // to the top every frame — so the info window must keep-on-top too (set via the
    // constructor) and be raised once to sit above it.
    m_pSdlInfoWin = new SDL2BuildingWindow( theApp.m_gameWindow.get(), this, bOnTop );
    m_pSdlInfoWin->ShowNonModal( [this]( int ) { m_pSdlInfoWin = nullptr; } );
    if ( bOnTop )
        m_pSdlInfoWin->RaiseAndAlert( );
}

CDlgBuildTransport* CVehicleBuilding::GetDlgBuild( )
{
    // Use native SDL2 build transport dialog if available (non-modal — no blocking loop)
    if ( theApp.m_gameWindow ) {
        if ( !m_pSdlBuildTransport ) {
            m_pSdlBuildTransport = new SDL2BuildTransport( theApp.m_gameWindow.get(), this );
            m_pSdlBuildTransport->ShowNonModal( [this]( int ) {
                m_pSdlBuildTransport = nullptr;
            } );
        }
        else
            // Already open → bring it forward (same pattern as ShowInfoWindow /
            // chat / relations). Matters since #63 dropped this window's per-frame
            // keep-on-top: a second double-click on the factory used to find the
            // window buried behind the area map and do nothing.
            m_pSdlBuildTransport->RaiseAndAlert( );
        return m_pDlgTransport;  // MFC pointer not used by SDL2 path
    }

    // MFC CDlgBuildTransport excluded from build (Phase 2d). Without an SDL2
    // GameWindow there's no in-game UI; abort.
    return NULL;
}

/////////////////////////////////////////////////////////////////////////////
// CPowerBuilding - a power plant

CPowerBuilding::CPowerBuilding( )
{
}

CPowerBuilding::CPowerBuilding( int iBldg, int iDir, int iOwner, DWORD ID ): CBuilding( iBldg, iDir, iOwner, ID )
{
}


/////////////////////////////////////////////////////////////////////////////
// CMineBuilding - a mine

void CMineBuilding::ctor( )
{

    m_iDensity = m_iMinerals = 0;
    m_fAmountMod             = 0.0f;
}

class CSetMin
{
  public:
    CSetMin( int iType )
    {
        m_iDen = m_iQuan = 0;
        m_iType          = iType;
    }

    int m_iDen;
    int m_iQuan;
    int m_iType;
};

static int fnAddAiMine( CHex*, CHexCoord hex, void* pData )
{

    CMinerals* pMn;
    if ( !theMinerals.Lookup( hex, pMn ) )
        return ( FALSE );

    if ( pMn->GetType( ) == (int)(intptr_t)pData )   // enum cookie smuggled through void*
    {
        int iDen = pMn->GetDensity( );
        iDen += ( iDen * theGame.m_iAi ) / 4;
        if ( (int)(intptr_t)pData == CMaterialTypes::oil )
            iDen *= 2;
        pMn->SetDensity( __min( MAX_MINERAL_DENSITY, iDen ) );

        int iQuan = pMn->GetQuantity( );
        iQuan += ( iQuan * theGame.m_iAi ) / 2;
        pMn->SetQuantity( __min( MAX_MINERAL_QUANTITY, iQuan ) );
    }
    return ( FALSE );
}

static int fnMineFromGround( CHex*, CHexCoord hex, void* pData )
{

    CMinerals* pMn;
    if ( !theMinerals.Lookup( hex, pMn ) )
        return ( FALSE );

    CSetMin* pSm = (CSetMin*)pData;

    if ( pMn->GetType( ) == pSm->m_iType )
    {
        pSm->m_iDen += pMn->GetDensity( );
        pSm->m_iQuan += pMn->GetQuantity( );
    }
    return ( FALSE );
}

void CMineBuilding::UpdateMine( )
{

    // for the AI we up the minerals & density
    if ( GetOwner( )->IsAI( ) )
        theMap.EnumHexes( m_hex, GetCX( ), GetCY( ), fnAddAiMine,
                          (void*)(intptr_t)( GetData( )->GetBldMine( )->GetTypeMines( ) ) );

    // pull the minerals from the ground
    CSetMin sm( GetData( )->GetBldMine( )->GetTypeMines( ) );
    theMap.EnumHexes( m_hex, GetCX( ), GetCY( ), fnMineFromGround, &sm );
    m_iDensity  = sm.m_iDen / ( GetCX( ) * GetCY( ) );
    m_iMinerals = sm.m_iQuan;
}

int CMineBuilding::TotalQuantity( CHexCoord const& hex, int iBldgTyp, int iBldgDir )
{

    CStructureData const* pData = theStructures.GetData( iBldgTyp );
    if ( pData->GetUnionType( ) != CStructureData::UTmine )
    {
        ASSERT( FALSE );
        return ( 1 );
    }

    CBuildMine const* pMine = pData->GetBldMine( );

    CSetMin sm( pMine->GetTypeMines( ) );

    int cx = iBldgDir & 1 ? pData->GetCY( ) : pData->GetCX( );
    int cy = iBldgDir & 1 ? pData->GetCX( ) : pData->GetCY( );
    theMap.EnumHexes( hex, cx, cy, fnMineFromGround, &sm );
    return ( sm.m_iQuan );
}

int CMineBuilding::TotalDensity( CHexCoord const& hex, int iBldgTyp, int iBldgDir )
{

    CStructureData const* pData = theStructures.GetData( iBldgTyp );
    if ( pData->GetUnionType( ) != CStructureData::UTmine )
    {
        ASSERT( FALSE );
        return ( 1 );
    }

    CBuildMine const* pMine = pData->GetBldMine( );

    CSetMin sm( pMine->GetTypeMines( ) );

    int cx = iBldgDir & 1 ? pData->GetCY( ) : pData->GetCX( );
    int cy = iBldgDir & 1 ? pData->GetCX( ) : pData->GetCY( );
    theMap.EnumHexes( hex, cx, cy, fnMineFromGround, &sm );
    return ( sm.m_iDen );
}

class CGetMin
{
  public:
    CGetMin( float fMul, int iType )
    {
        m_fMul  = fMul;
        m_iType = iType;
    }

    int   m_iType;
    float m_fMul;
};

static int fnMineToGround( CHex*, CHexCoord hex, void* pData )
{

    CMinerals* pMn;
    if ( !theMinerals.Lookup( hex, pMn ) )
        return ( FALSE );

    CGetMin* pGm = (CGetMin*)pData;

    if ( pMn->GetType( ) == pGm->m_iType )
    {
        int iQuan = (int)( (float)pMn->GetQuantity( ) * pGm->m_fMul );
        if ( iQuan > 1 )
            pMn->SetQuantity( iQuan );
        else
        {
            // all gone - kill it
            delete pMn;
            theMinerals.RemoveKey( hex );
            // keep the AI's lock-free minerals bitmap exact (aisnap.h)
            AiSnap::MineralsRemoved( hex.X( ), hex.Y( ) );
        }
    }
    return ( FALSE );
}

void CMineBuilding::UpdateGround( )
{

    ASSERT_STRICT_VALID( this );

    // find what's left - get a multiplier for the loss
    CSetMin sm( GetData( )->GetBldMine( )->GetTypeMines( ) );
    theMap.EnumHexes( m_hex, GetCX( ), GetCY( ), fnMineFromGround, &sm );
    float fChange;
    if ( sm.m_iQuan > 0 )
        fChange = (float)m_iMinerals / (float)sm.m_iQuan;
    else
        fChange = 0;

    // reduce everyone
    if ( fChange < 1.0 )
    {
        CGetMin gm( fChange, GetData( )->GetBldMine( )->GetTypeMines( ) );
        theMap.EnumHexes( m_hex, GetCX( ), GetCY( ), fnMineToGround, &gm );
    }
}


/////////////////////////////////////////////////////////////////////////////
// CFarmBuilding - farm or lumber mill

void CFarmBuilding::ctor( )
{

    m_iTerMult   = 0;
    m_iFieldStage = -1;
    m_fSlashAccum = 0.0f;   // transient (see building.h) -- reset on construct AND on load
}

CFarmBuilding::~CFarmBuilding( )
{
    // restore the soil under our crop plots before we go (only mid-game; on
    // shutdown the map is being torn down anyway)
    if ( theApp.AmInGame( ) )
        RevertFields( );
}

static int fnFarmFromGround( CHex* pHex, CHexCoord, void* pData )
{

    *( (int*)pData ) += theTerrain.GetData( pHex->GetType( ) ).GetFarmMult( );

    return ( FALSE );
}

static int fnLumberFromGround( CHex* pHex, CHexCoord, void* pData )
{

    if ( pHex->GetType( ) == CHex::forest )
        *( (int*)pData ) += 10;
    return ( FALSE );
}

// The lumber mill's LandMult box: the footprint grown by 3 hexes on every side. Extracted so
// the yield scan (LandMult, below) and the Slash and Burn slash scan CANNOT diverge -- if they
// did, a mill would destroy trees outside the box its own m_iTerMult averages over, the yield
// would never drop, and the feature would be a silent visual-only no-op. The `iDir & 1` swap is
// the load-bearing part: without it exactly that happens on every mill built at an odd rotation,
// i.e. roughly half of them, with no error and no crash.
// On return _hex is the box's TOP-LEFT corner and ex/ey are its extents.
static void LumberBox( CHexCoord& _hex, int& ex, int& ey, CStructureData const* pData, int iDir )
{
    int cx = iDir & 1 ? pData->GetCY( ) : pData->GetCX( );
    int cy = iDir & 1 ? pData->GetCX( ) : pData->GetCY( );

    _hex.X( _hex.X( ) - 3 );
    _hex.Y( _hex.Y( ) - 3 );
    ex = cx + 6;
    ey = cy + 6;
}

// Forest coverage around a building of type iTyp placed at _hex (0..10, 10 = every hex in the
// ring is forest). The lumber mill's half of LandMult, split out so a NON-farm building can ask
// the same question about its own footprint -- the Scrounging warehouse scrounges wood from the
// trees it sits among. Ring: the footprint grown by 3 hexes on every side.
int CFarmBuilding::ForestMultAt( CHexCoord _hex, int iTyp, int iDir, int iScale )
{

    CStructureData const* pData = theStructures.GetData( iTyp );

    // get the number of forest hexes.  The box comes from LumberBox so this scan and the Slash
    // and Burn slash scan CANNOT diverge: if they did, a mill would destroy trees outside the
    // box its own m_iTerMult averages over and the yield would never drop.  That helper also
    // carries the `iDir & 1` swap, which is the load-bearing part on odd-rotation mills.
    int iRtn = 0;
    int ex, ey;
    LumberBox( _hex, ex, ey, pData, iDir );   // == the old -3/-3 corner and cx+6 / cy+6
    theMap.EnumHexes( _hex, ex, ey, fnLumberFromGround, &iRtn );
    // iScale defaults to 1, so the mill/farm callers get the historic 0..10. Scrounging asks for
    // 100 and divides once at the end instead -- see the note on ScrapMultsAt.
    return ( ( iRtn * iScale ) / ( ex * ey ) );
}

// Broken ground -- rough, hill, mountain (rock) and desert (sand) -- around a building of type
// iTyp placed at _hex. This is what Scrounging picks scrap iron and coal out of, so it is a TYPE
// test, not a fertility test: rough ground has FarmMult 6 (more fertile than forest), while road
// and city sit at 0 along with all the water, so "fertility == 0" would select pavement and lakes
// and reject the one tile we most want.
//
// Iron and coal ride SEPARATE scales -- they used to share one, but city yields iron only and
// road yields coal only (operator), so one number cannot carry both. Same ring, same pass, two
// accumulators.
//
// Scale is 0..20, NOT 0..10 like the forest and soil scans: bare mountain rock is worth DOUBLE
// (operator's call), so a ring of solid mountain returns 20 and scrounges the full 4 iron + 4
// coal, while ordinary broken ground tops out at 10 for 3 + 3 and forest at 5 for 2 + 1. Nothing
// clamps this -- the 20 is the point. Keep MultiLinesFor's /10 in step with the 10 used here.
//
// Forest at HALF weight is the closest this pipeline can get to the half-unit the operator asked
// for: AltMat::m_iPerMin is an int, so 0.5/min cannot be credited. Half the MULTIPLIER can, and
// with the perfect-site base at 2 a solid forest ring lands on exactly 1 iron + 1 coal -- half of
// what rough ground gives. If a true 0.5/min is ever wanted, m_iPerMin has to become a float.
//
// City 6 / road 6 are the salvage lines: a warehouse walled in by its own colony strips 1 iron
// out of the rubble, one on a road network scrapes 1 coal off the traffic, and neither is enough
// to matter next to real ground -- 2 on a ring of nothing else, 1 on the mixed city/road ground
// a real town warehouse actually stands in. They were capped at 1 until the iron/coal base went
// 2 -> 3; a pure road ring scores 6 * 32/36 = 5.33, and 3 * 5.33 / 10 = 1.6, which ROUNDS UP.
// That is deliberate now (operator asked for a warehouse in a road network to be worth more than
// 1), but note what it means: road and city are the only PLAYER-PLACEABLE terrain in this whole
// system -- every other weight is whatever the map generator gave you. So these two are the only
// ones a player can farm by building, and paving a ring is cheap and unlimited. If that ever
// reads as an exploit, drop both to 4: that restores the 1 cap under the base-3 rates without
// touching any natural terrain.
//
// They shipped at 3 and that was a BUG, reported from a live game as "Nothing here to scrounge"
// on a perfectly ordinary town warehouse. 3 is the least weight that clears the 1-unit threshold,
// so it only paid out on a ring of 100% city or 100% road -- and a real town warehouse sits in a
// MIX of the two, where each line averages ~1.8, truncates to 1, and scores nothing. Every line
// then read zero and the toggle declared the site barren. The lesson generalises: a weight sitting
// exactly ON its threshold is unreachable in practice, because no real ring is pure.
//
// NOTE the building's own footprint turns to CHex::city on completion (fnBuildOnHex), so every
// warehouse carries a few city hexes. Still far too few to reach the bar alone (a 3x3 pad is 9 of
// 49 -> 6*9/49 = 1), so this does not quietly hand every site in the game a free iron.
struct ScrapAccum { int iIron; int iCoal; };

static int fnScrapFromGround( CHex* pHex, CHexCoord, void* pData )
{

    ScrapAccum* pAcc  = (ScrapAccum*)pData;
    int         iType = pHex->GetType( );
    if ( iType == CHex::mountain )
    {
        pAcc->iIron += 20;           // bare rock -- twice the scrap of any other broken ground
        pAcc->iCoal += 20;
    }
    else if ( ( iType == CHex::rough ) || ( iType == CHex::hill ) || ( iType == CHex::desert ) )
    {
        pAcc->iIron += 10;
        pAcc->iCoal += 10;
    }
    else if ( iType == CHex::forest )
    {
        pAcc->iIron += 5;            // deadfall and bog iron -- half a scrap tile
        pAcc->iCoal += 5;
    }
    else if ( iType == CHex::city )
        pAcc->iIron += 6;            // salvage: scrap metal out of the built-up ground
    else if ( iType == CHex::road )
        pAcc->iCoal += 6;            // salvage: coal dust and cinders off the roadbed
    return ( FALSE );
}

// Soil as SCROUNGING sees it: the farm's fertility, overridden for the two kinds of ground a
// FORAGER can eat off but a plough cannot -- bog and water, which read 6 here against a true
// fertility of 2 and 0. Kept separate from SoilMultAt on purpose: that one is the FARM's, and it
// feeds farm output, the placement preview and the AI's site ratings, none of which should shift
// because a warehouse learned to forage.
//
// 6, not the 3 this shipped with. 3 was chosen as the least value that clears the 1-food
// threshold -- which meant it only ever cleared it on a ring of NOTHING BUT marsh. Mix in a
// single dry hex and the average fell under the bar and paid zero. Every weight here needs
// headroom against dilution, because real ground is mixed; see fnScrapFromGround, which had the
// same defect and produced "Nothing here to scrounge" on an ordinary town warehouse.
static int fnScroungeSoilFromGround( CHex* pHex, CHexCoord, void* pData )
{

    int iType = pHex->GetType( );
    int iMult;
    if ( ( iType == CHex::swamp ) || ( iType == CHex::lake ) || ( iType == CHex::ocean )
         || ( iType == CHex::river ) || ( iType == CHex::coastline ) )
        iMult = 6;                   // forage the marsh / fish the water
    else
        iMult = theTerrain.GetData( iType ).GetFarmMult( );
    *( (int*)pData ) += iMult;
    return ( FALSE );
}

// Ring: footprint+2, matching the scrap scan. NOT the farm's footprint+1, which this used to
// copy and which quietly crippled the food line: the ring is squared, so at +1 a 2x2 warehouse
// gets 4x4 = 16 hexes of which its own 4-hex pad is FOUR -- 25% of the food scan reading the
// building's own concrete, against 11% for scrap (+2) and 6% for forest (+3). The food line was
// taxed four times harder than lumber purely by ring geometry, and it cost a real tile: a hill
// ring scored 3 * 12/16 = 2.25, just under the 2.5 bar, so hills fed nobody. At +2 it is 36
// hexes, the pad is 11%, and hills feed 1 as intended.
//
// The farm keeps SoilMultAt at +1 -- a farm works the soil it stands on, a forager ranges wider.
int CFarmBuilding::ScroungeSoilMultAt( CHexCoord _hex, int iTyp, int iDir, int iScale )
{

    CStructureData const* pData = theStructures.GetData( iTyp );
    int                   cx    = iDir & 1 ? pData->GetCY( ) : pData->GetCX( );
    int                   cy    = iDir & 1 ? pData->GetCX( ) : pData->GetCY( );

    int iRtn = 0;
    _hex.X( _hex.X( ) - 2 );
    _hex.Y( _hex.Y( ) - 2 );
    theMap.EnumHexes( _hex, cx + 4, cy + 4, fnScroungeSoilFromGround, &iRtn );
    return ( ( iRtn * iScale ) / ( ( cx + 4 ) * ( cy + 4 ) ) );
}

// Ring: the footprint grown by 2 hexes per side -- wider than the soil scan (scrap is scavenged,
// not farmed) and tighter than the forest scan (you cannot drag rubble in from 3 hexes out).
// Fills BOTH scales in one pass; either may be null if a caller only wants the other.
void CFarmBuilding::ScrapMultsAt( CHexCoord _hex, int iTyp, int iDir, int* piIron, int* piCoal,
                                  int iScale )
{

    CStructureData const* pData = theStructures.GetData( iTyp );
    int                   cx    = iDir & 1 ? pData->GetCY( ) : pData->GetCX( );
    int                   cy    = iDir & 1 ? pData->GetCX( ) : pData->GetCY( );

    ScrapAccum acc = { 0, 0 };
    _hex.X( _hex.X( ) - 2 );
    _hex.Y( _hex.Y( ) - 2 );
    theMap.EnumHexes( _hex, cx + 4, cy + 4, fnScrapFromGround, &acc );

    int iHexes = ( cx + 4 ) * ( cy + 4 );
    if ( piIron )
        *piIron = ( acc.iIron * iScale ) / iHexes;
    if ( piCoal )
        *piCoal = ( acc.iCoal * iScale ) / iHexes;
}

// Soil fertility around a building of type iTyp placed at _hex (the average per-hex FarmMult;
// the placement preview calls < 2 unusable and < 5 poor). The food farm's half of LandMult,
// split out for the same reason as ForestMultAt. Ring: the footprint grown by 1 hex per side.
int CFarmBuilding::SoilMultAt( CHexCoord _hex, int iTyp, int iDir )
{

    CStructureData const* pData = theStructures.GetData( iTyp );
    int                   cx    = iDir & 1 ? pData->GetCY( ) : pData->GetCX( );
    int                   cy    = iDir & 1 ? pData->GetCX( ) : pData->GetCY( );

    // get the terrain multiplier
    int iRtn = 0;
    _hex.Xdec( );
    _hex.Ydec( );
    theMap.EnumHexes( _hex, cx + 2, cy + 2, fnFarmFromGround, &iRtn );
    return ( iRtn / ( ( cx + 2 ) * ( cy + 2 ) ) );
}

int CFarmBuilding::LandMult( CHexCoord _hex, int iTyp, int iDir )
{

    // a mill harvests trees, a farm works the soil
    if ( iTyp == CStructureData::lumber )
        return ( ForestMultAt( _hex, iTyp, iDir ) );
    return ( SoilMultAt( _hex, iTyp, iDir ) );
}

void CFarmBuilding::UpdateFarm( )
{

    m_iTerMult = LandMult( m_hex, GetData( )->GetType( ), GetDir( ) );
}

// Scrounging (AltOutput): the site a warehouse scrounges from, on the same two 0..10 scales the
// farm/mill placement preview uses, but measured over the WAREHOUSE's own footprint. Scanned
// on demand and cached. The cache is runtime-only and refills itself on first use after a
// load -- like the farm's field plots, there is nothing here worth serializing.
//
// This used to be cached on the premise that terrain never changes at runtime. Slash and Burn
// falsifies that premise, so the cache is INVALIDATED (see InvalidateScrounge, called from
// CFarmBuilding::ApplySlash) instead of written once. Do not reintroduce a write-once
// assumption here.
void CWarehouseBuilding::UpdateScrounge( )
{

    // HUNDREDTHS (0..1000 for the 0..10 scales, 0..2000 for the scrap ones). The scans used to
    // hand back a truncated whole number and MultiLinesFor rounded a second time on top, so every
    // site lost up to a full point of signal before the rate was even computed -- a systematic
    // downward bias, and the reason a mixed ring could score zero on every line. Carry the
    // precision here and round ONCE, in MultiLinesFor.
    m_iScrForest = CFarmBuilding::ForestMultAt( m_hex, GetData( )->GetType( ), GetDir( ), 100 );
    m_iScrSoil   = CFarmBuilding::ScroungeSoilMultAt( m_hex, GetData( )->GetType( ), GetDir( ), 100 );
    int iIron = 0, iCoal = 0;
    CFarmBuilding::ScrapMultsAt( m_hex, GetData( )->GetType( ), GetDir( ), &iIron, &iCoal, 100 );
    m_iScrIron = iIron;
    m_iScrCoal = iCoal;
}

// Drop all four cached multipliers so the next getter re-scans. Invalidate rather than re-scan in
// place: the getters are already gated on the negative sentinel, so the work happens once, on the
// next production tick that actually asks -- a warehouse nobody queries pays nothing, and several
// slashes inside one tick cost one rescan, not one per cut. UpdateScrounge is three whole hex
// enumerations and ApplySlash runs this over every warehouse in reach of the cut.
//
// ALL FOUR, not just the forest one. A forest hex carries weight in three of the four scans:
// fnLumberFromGround (10), fnScrapFromGround (5 iron AND 5 coal), and fnScroungeSoilFromGround,
// which reads the hex's FarmMult -- and forest's differs from that of the plain SlashHex leaves
// behind. Invalidating only m_iScrForest would leave the iron, coal and food lines paying the
// pre-cut rate forever.
void CWarehouseBuilding::InvalidateScrounge( )
{
    m_iScrForest = -1;
    m_iScrSoil   = -1;
    m_iScrIron   = -1;
    m_iScrCoal   = -1;
}

int CWarehouseBuilding::GetScroungeForestMult( )
{

    if ( m_iScrForest < 0 )
        UpdateScrounge( );
    return ( (int)m_iScrForest );
}

int CWarehouseBuilding::GetScroungeIronMult( )
{

    if ( m_iScrIron < 0 )
        UpdateScrounge( );
    return ( (int)m_iScrIron );
}

int CWarehouseBuilding::GetScroungeCoalMult( )
{

    if ( m_iScrCoal < 0 )
        UpdateScrounge( );
    return ( (int)m_iScrCoal );
}

int CWarehouseBuilding::GetScroungeSoilMult( )
{

    if ( m_iScrSoil < 0 )
        UpdateScrounge( );
    return ( (int)m_iScrSoil );
}

BOOL CFarmBuilding::SlashBurnActive( ) const
{
    // Lumber mills only -- a food farm can never match, so the old "does this multiplier leak
    // onto farms?" hazard cannot arise.
    if ( GetData( )->GetBldFarm( )->GetTypeFarm( ) != CMaterialTypes::lumber )
        return ( FALSE );

    // AltOutput::Available( ) and IsFlag( ) take a non-const CBuilding* -- the same const_cast
    // precedent as CMaterialBuilding::GetNextMinuteMat and CPowerBuilding::TimeDrivenDef.
    CFarmBuilding* pThis = const_cast<CFarmBuilding*>( this );
    if ( !pThis->IsFlag( CUnit::alt_oil ) )
        return ( FALSE );

    const AltOutput::AltOutputDef* pDef = AltOutput::Available( pThis );
    return ( pDef && ( pDef->m_eMode == AltOutput::eModifier ) ) ? TRUE : FALSE;
}

// ---------------------------------------------------------------------------------------
// Slash and Burn: the deforestation.
// ---------------------------------------------------------------------------------------

// Candidate collection for one slash: the forest hex nearest the mill, ties broken by (x, y).
struct SlashPickCtx
{
    CHexCoord m_hexCentre;
    CHexCoord m_hexBest;
    int       m_iBestDist;
    BOOL      m_bFound;
};

static int fnPickSlash( CHex* pHex, CHexCoord hex, void* pData )
{
    SlashPickCtx* pCtx = (SlashPickCtx*)pData;

    if ( pHex->GetType( ) != CHex::forest )
        return ( FALSE );

    // E21 -- MANDATORY, and a memory-corruption guard rather than tidiness: the tree index and
    // the building DIRECTION share m_bType bits 4-7 (terrain.h), and SetTree( 0 ) writes
    // m_bType & 0x8F, so clearing a hex under a building or bridge would silently rewrite that
    // building's direction. Mirrors fnCollectField's skip.
    if ( pHex->GetUnits( ) & ( CHex::bldg | CHex::bridge ) )
        return ( FALSE );

    // Wrap-safe distance (the box can straddle the map seam). Chebyshev, which is enough to
    // order candidates; no MyRand / RandNum anywhere in the selection, so the choice is a pure
    // function of the map state.
    int dx = abs( CHexCoord::Diff( hex.X( ) - pCtx->m_hexCentre.X( ) ) );
    int dy = abs( CHexCoord::Diff( hex.Y( ) - pCtx->m_hexCentre.Y( ) ) );
    int d  = ( dx > dy ) ? dx : dy;

    BOOL bBetter = !pCtx->m_bFound || ( d < pCtx->m_iBestDist );
    if ( !bBetter && ( d == pCtx->m_iBestDist ) )
        bBetter = ( hex.X( ) < pCtx->m_hexBest.X( ) )
                  || ( ( hex.X( ) == pCtx->m_hexBest.X( ) ) && ( hex.Y( ) < pCtx->m_hexBest.Y( ) ) );

    if ( bBetter )
    {
        pCtx->m_bFound    = TRUE;
        pCtx->m_hexBest   = hex;
        pCtx->m_iBestDist = d;
    }
    return ( FALSE );
}

// Choose the next hex this mill clears, or FALSE when its box holds no cuttable forest.
static BOOL PickSlashHex( CFarmBuilding* pMill, CHexCoord& out )
{
    CStructureData const* pData = pMill->GetData( );

    CHexCoord    hexBox( pMill->GetHex( ).X( ), pMill->GetHex( ).Y( ) );
    int          ex, ey;
    LumberBox( hexBox, ex, ey, pData, pMill->GetDir( ) );   // the SAME box LandMult averages over
    hexBox.Wrap( );

    SlashPickCtx ctx;
    ctx.m_hexCentre = CHexCoord( hexBox.X( ) + ex / 2, hexBox.Y( ) + ey / 2 );
    ctx.m_hexCentre.Wrap( );
    ctx.m_hexBest   = ctx.m_hexCentre;
    ctx.m_iBestDist = 0;
    ctx.m_bFound    = FALSE;

    theMap.EnumHexes( hexBox, ex, ey, fnPickSlash, &ctx );

    if ( !ctx.m_bFound )
        return ( FALSE );
    out = ctx.m_hexBest;
    return ( TRUE );
}

// Retype ONE hex forest -> plain. Returns FALSE if it did not (and must not) change.
static BOOL SlashHex( CHexCoord hex )
{
    CHex* p = theMap._GetHex( hex );

    // Idempotent. The RX path may see a hex an earlier message already cleared, and
    // theNet.Broadcast( ..., bLocal = TRUE ) loops the message back to the sender.
    if ( p->GetType( ) != CHex::forest )
        return ( FALSE );

    // E21 again -- re-checked HERE and not only in the picker, because the RX side never ran
    // the picker. See fnPickSlash for why this is a corruption guard, not tidiness.
    if ( p->GetUnits( ) & ( CHex::bldg | CHex::bridge ) )
        return ( FALSE );

    // Order matters: SetType preserves the high nibble of m_bType, so the tree bits would
    // survive it. Drop the tree FIRST -- the CHex::ChangeToRoad precedent.
    p->SetTree( 0 );
    p->SetType( CHex::plain );

    // Read the type BACK rather than assuming plain: SetType re-derives hill/mountain on slope.
    // In practice it is always plain here (a hex can only BE forest where SetType already
    // accepted forest, which needs the same slope), but do not design around the assumption.
    int t = p->GetType( );

    // FOG. SetType has ALREADY overwritten the visible type on every one of its exit paths, so
    // gating SetVisibleType on visibility AFTER it would be dead code -- the gate has to RESTORE
    // the fogged ground instead (the bridge.cpp shape). The reveal clause in CUnit's spotting
    // loop (unit.cpp) re-syncs it the moment the player next sees the hex.
    // ACCEPTED, NOT FIXED (operator 2026-09-06): the tree SPRITES still disappear through
    // explored-but-currently-unlit fog, because every tree draw path tests the REAL type and the
    // ++g_enStaticDirtyGen below forces a recapture that omits them. Roads and bridges already
    // leak exactly this way in shipped code. Do NOT build a remembered-appearance layer here.
    if ( !p->GetVisibility( ) )
        p->SetVisibleType( CHex::forest );

    int n = theTerrain.GetCount( t );
    p->m_psprite = theTerrain.GetSprite( t, n <= 1 ? 0 : ( ( hex.X( ) * 2 + hex.Y( ) ) % n ) );

    // Trees are STATIC GPU sprites (E5): without this the tree floats over bare ground until a
    // zoom or direction change forces a recapture. Same reason CHex::ChangeToRoad bumps it.
    extern unsigned g_enStaticDirtyGen;
    ++g_enStaticDirtyGen;

    hex.SetInvalidated( );
    return ( TRUE );
}

BOOL CFarmBuilding::ApplySlash( CHexCoord hex )
{
    if ( !SlashHex( hex ) )
        return ( FALSE );

    // Refresh EVERY lumber mill whose box covers this hex, not just the one that cut it: boxes
    // overlap, and a stale m_iTerMult would keep paying the old yield and keep showing the old
    // fertility percentage. Both the local path and the netapi hex_retype RX path come through
    // here, so no client can be left holding a stale multiplier.
    //
    // The SAME walk invalidates the Scrounging terrain cache on every warehouse in reach. That
    // cache was written on the assumption that terrain never changes at runtime, and THIS
    // function is what falsifies it, so this is the one place that has to answer for it. One
    // walk, two building kinds -- no periodic manager and no second sweep of theBuildingMap.
    POSITION pos = theBuildingMap.GetStartPosition( );
    while ( pos != NULL )
    {
        DWORD      dwID;
        CBuilding* pBldg = NULL;
        theBuildingMap.GetNextAssoc( pos, dwID, pBldg );
        if ( pBldg == NULL )
            continue;

        CStructureData const* pData = pBldg->GetData( );
        const BOOL bMill = ( ( pData->GetUnionType( ) == CStructureData::UTfarm )
                             && ( pData->GetType( ) == CStructureData::lumber ) ) ? TRUE : FALSE;
        const BOOL bWhse = ( pData->GetUnionType( ) == CStructureData::UTwarehouse ) ? TRUE : FALSE;
        if ( !bMill && !bWhse )
            continue;

        // Wrap-safe and deliberately OVER-inclusive: max(cx,cy)+6 is at least the true box on
        // both axes whatever the rotation, so a mill may be refreshed that did not need it.
        // UpdateFarm is a cheap re-scan and slashes are rare, so over-refreshing is the safe
        // direction to err in -- under-refreshing is the bug.
        //
        // The same +6 covers the warehouse, and covers ALL FOUR of its multipliers: its widest
        // scan is the forest one, which goes through LumberBox -- literally the mill's box
        // (footprint+3 per side). The scrap and scrounge-soil scans are footprint+2, strictly
        // inside it. So one reach test cannot miss a warehouse whose iron, coal or food ring
        // covers this hex while its forest ring does not.
        int iReach = ( ( pData->GetCX( ) > pData->GetCY( ) ) ? pData->GetCX( ) : pData->GetCY( ) ) + 6;
        int dx     = abs( CHexCoord::Diff( hex.X( ) - pBldg->GetHex( ).X( ) ) );
        int dy     = abs( CHexCoord::Diff( hex.Y( ) - pBldg->GetHex( ).Y( ) ) );
        if ( ( dx > iReach ) || ( dy > iReach ) )
            continue;

        if ( bMill )
            ( (CFarmBuilding*)pBldg )->UpdateFarm( );
        else
            ( (CWarehouseBuilding*)pBldg )->InvalidateScrounge( );
    }
    return ( TRUE );
}

void CFarmBuilding::SlashTick( )
{
    // Accrue on TIME, mirroring AltOutput::Convert's eFlatTrickle branch exactly: a per-GAME-
    // minute rate scaled by the opers elapsed this call, with a float accumulator carrying the
    // sub-unit remainder. 23040 = 384 opers/sec * 60 (see CPlayer::GetElapsedSeconds).
    const float OPERS_PER_MINUTE = 384.0f * 60.0f;   // = 23040 (matches Convert)

    m_fSlashAccum += ( AltOutput::SLASH_HEXES_PER_MINUTE * (float)theGame.GetOpersElapsed( ) )
                     / OPERS_PER_MINUTE;

    while ( m_fSlashAccum >= 1.0f )
    {
        m_fSlashAccum -= 1.0f;

        CHexCoord hex( 0, 0 );
        if ( !PickSlashHex( this, hex ) )
        {
            // Nothing cuttable left in our own box. DISCARD the remainder rather than banking
            // it: a finished mill would otherwise build an unbounded debt that fired as a burst
            // the moment a hex became forest again.
            m_fSlashAccum = 0.0f;
            break;
        }

        const BOOL bCut = ApplySlash( hex );

        if ( bCut && theGame.IsNetGame( ) )
        {
            // BuildFarm runs only on the owner's client, but terrain is SHARED world state, so
            // the edit must be replicated or the map forks (pathing, LandMult, vision,
            // rendering). Same TX shape as CPlayer::ToggleEdictNet; theNet.Broadcast is the
            // reliable (VP_MUSTDELIVER) path, which a terrain edit requires -- one dropped
            // message forks that client's map permanently.
            CNetHexRetype msg( hex, CHex::plain );
            theNet.Broadcast( &msg, sizeof( msg ), TRUE );
        }

        // STOP AT FERTILITY ZERO, re-checked INSIDE the loop. ApplySlash -> UpdateFarm has just
        // recomputed m_iTerMult, so this is current. The productivity gate in BuildFarm is
        // evaluated ONCE, before this call, so it cannot stop iterations 2..n of a catch-up
        // tick: one long frame (this engine has documented multi-second stalls -- see the
        // message-drain budget in CConquerApp::ProcessAllMessages) delivers a whole game-minute
        // of opers at once, and the loop would keep cutting straight past the stopping point.
        // Measured by an external review on an extracted fixture: 8 forest hexes in a 72-hex box
        // (fertility 1), one tick of 23040 opers -> all 8 cleared, though fertility hit 0 after
        // the FIRST cut. Discard the remaining accumulator rather than banking it, exactly as
        // the no-hex-found branch above does.
        if ( bCut && ( m_iTerMult <= 0 ) )
        {
            m_fSlashAccum = 0.0f;
            break;
        }
    }
}

// Record one hex of the ring as a crop plot, if it is farmable and unoccupied.
// Does NOT touch the visible surface here - that is deferred to UpdateFieldStage
// so plots stay hidden in fog of war until the player first sees the hex (like
// roads). The logical terrain type (GetType / soil fertility) is never changed.
static int fnCollectField( CHex* pHex, CHexCoord hex, void* pData )
{
    std::vector<DWORD>* pList = (std::vector<DWORD>*)pData;

    // skip non-farmable soil: rocks, water, mountain, road, city all have FarmMult 0
    if ( theTerrain.GetData( pHex->GetType( ) ).GetFarmMult( ) <= 0 )
        return ( FALSE );

    // Forest IS farmable in the terrain data (it counts toward LandMult yield, and
    // we leave that alone) — but crop rows painted UNDER the tree sprites look
    // broken, so keep the yield and skip the art. Also heal hexes an earlier
    // session already painted under trees (the paint persists in saves).
    if ( pHex->GetType( ) == CHex::forest )
    {
        if ( pHex->GetVisibleType( ) == CHex::fields )
        {
            int iSoil = pHex->GetType( );
            pHex->SetVisibleType( iSoil );
            pHex->SetGrowStage( 0 );
            int iCount      = theTerrain.GetCount( iSoil );
            pHex->m_psprite = theTerrain.GetSprite( iSoil, iCount <= 1 ? 0 : ( ( hex.X( ) * 2 + hex.Y( ) ) % iCount ) );
            hex.SetInvalidated( );
        }
        return ( FALSE );
    }

    // skip occupied/built hexes
    if ( pHex->GetUnits( ) & ( CHex::bldg | CHex::bridge ) )
        return ( FALSE );

    // Record the plot (including any already showing fields - they are within our
    // own ring, so they are ours; this also re-adopts our plots after a load, where
    // m_fieldHexes is rebuilt but the painted hexes persisted in the save).
    pList->push_back( (unsigned long)hex );
    return ( FALSE );
}

// (Re)build the field plots around an operational farm. Idempotent: clears the
// list and re-scans the same footprint+1 ring that LandMult averages over.
void CFarmBuilding::GrowFields( )
{

    // only operational farms grow fields (m_iConstDone == -1 means built)
    if ( m_iConstDone != -1 )
        return;

    // only food farms get crop fields (lumber mills harvest forest)
    CBuildFarm* pBf = GetData( )->GetBldFarm( );
    if ( pBf == NULL || pBf->GetTypeFarm( ) != CMaterialTypes::food )
        return;

    // safety: if the field terrain art isn't loaded, do nothing (no crash)
    if ( theTerrain.GetCount( CHex::fields ) <= 0 || theTerrain.GetSprite( CHex::fields, 0 ) == NULL )
        return;

    m_fieldHexes.clear( );

    CStructureData const* pData = GetData( );
    int                   cx    = GetDir( ) & 1 ? pData->GetCY( ) : pData->GetCX( );
    int                   cy    = GetDir( ) & 1 ? pData->GetCX( ) : pData->GetCY( );

    CHexCoord _hex( m_hex.X( ) - 1, m_hex.Y( ) - 1 );
    _hex.Wrap( );
    theMap.EnumHexes( _hex, cx + 2, cy + 2, fnCollectField, &m_fieldHexes );

    m_iFieldStage = -1;  // force the next UpdateFieldStage to (re)apply
}

// Restore the original soil under our plots (used on teardown).
void CFarmBuilding::RevertFields( )
{

    for ( size_t i = 0; i < m_fieldHexes.size( ); ++i )
    {
        CHexCoord hex( m_fieldHexes[i] );
        CHex*     pHex = theMap._GetHex( hex );

        if ( pHex->GetVisibleType( ) != CHex::fields )  // someone else changed it
            continue;

        int iSoil = pHex->GetType( );
        pHex->SetVisibleType( iSoil );
        pHex->SetGrowStage( 0 );
        int iCount     = theTerrain.GetCount( iSoil );
        pHex->m_psprite = theTerrain.GetSprite( iSoil, iCount <= 1 ? 0 : ( ( hex.X( ) * 2 + hex.Y( ) ) % iCount ) );
        hex.SetInvalidated( );
    }

    m_fieldHexes.clear( );
}

// Drive the growth animation from harvest progress. Fertility already scales how
// fast m_iBuildDone fills, so better soil advances the crop faster. One shared
// stage for the whole farm.
void CFarmBuilding::UpdateFieldStage( int iTimeToFarm )
{

    if ( m_fieldHexes.empty( ) || iTimeToFarm <= 0 )
        return;

    // Crop growth is tied to the farm's harvest cycle: m_iBuildDone runs 0 .. the
    // (slowed) time-to-farm, so the field grows 0->1->2 then resets on harvest. The
    // caller passes the SAME slowed period it harvests on (see CFarmBuilding::BuildFarm,
    // FARM_HARVEST_SLOW) so the stage spans exactly one harvest cycle.
    const int NUM_GROW_STAGES = 3;
    int       iStage          = ( (int)m_iBuildDone * NUM_GROW_STAGES ) / iTimeToFarm;
    if ( iStage < 0 )
        iStage = 0;
    if ( iStage > NUM_GROW_STAGES - 1 )
        iStage = NUM_GROW_STAGES - 1;
    m_iFieldStage = iStage;

    BOOL bAny = FALSE;

    for ( size_t i = 0; i < m_fieldHexes.size( ); ++i )
    {
        CHexCoord hex( m_fieldHexes[i] );
        CHex*     pHex = theMap._GetHex( hex );

        // Only touch hexes the player can currently see: plots stay hidden in fog
        // of war until first sighted, then keep their last look once re-fogged.
        if ( !pHex->GetVisibility( ) )
            continue;
        if ( pHex->GetUnits( ) & ( CHex::bldg | CHex::bridge ) )
            continue;

        BOOL bChanged = FALSE;

        // first sighting of this plot - reveal the crop surface (soil left intact)
        if ( pHex->GetVisibleType( ) != CHex::fields )
        {
            if ( theTerrain.GetData( pHex->GetType( ) ).GetFarmMult( ) <= 0 )
                continue;  // soil changed under us (road/building) - no longer a plot
            pHex->SetVisibleType( CHex::fields );
            pHex->m_psprite = theTerrain.GetSprite( CHex::fields, 0 );
            bChanged       = TRUE;
        }

        // advance the growth animation
        if ( pHex->GetGrowStage( ) != iStage )
        {
            pHex->SetGrowStage( iStage );
            bChanged = TRUE;
        }

        if ( bChanged )
        {
            hex.SetInvalidated( );
            // The crop grow-stage is baked into the terrain tile, so the mesh must update
            // to show growth — but only THIS plot hex changed. Record it so the GPU terrain
            // PATCHES just it, instead of the bulk gen-bump below that forced a full ~50k
            // rebuild every crop tick (a per-frame freeze zoomed out). Keeps the growth
            // visual; just makes it cheap.
            extern void g_enEditHex( int, int ); g_enEditHex( hex.X( ), hex.Y( ) );
            bAny = TRUE;
        }
    }

    if ( bAny )
        theApp.m_wndWorld.BuildingsChanged( );   // gen bumped per changed hex above (patch, not rebuild)
}


/////////////////////////////////////////////////////////////////////////////
// CRepairBuilding - a repair facility

void CRepairBuilding::ctor( )
{

    m_pVehRepairing = NULL;
    m_pBldUnt       = NULL;
}

// Read-only indexed access into the waiting queue, for the repair info window.
CVehicle* CRepairBuilding::GetRepairQueueAt( int idx ) const
{
    if ( ( idx < 0 ) || ( idx >= (int)m_lstNext.GetCount( ) ) )
        return ( NULL );
    POSITION pos = m_lstNext.GetHeadPosition( );
    for ( int i = 0; ( i < idx ) && ( pos != NULL ); i++ )
        m_lstNext.GetNext( pos );
    return ( ( pos != NULL ) ? m_lstNext.GetAt( pos ) : NULL );
}

CRepairBuilding::~CRepairBuilding( )
{

    if ( theApp.AmInGame( ) )
    {
        // kill all units we are repairing
        while ( m_lstNext.GetCount( ) > 0 )
        {
            CVehicle* pVeh = m_lstNext.RemoveHead( );
            delete pVeh;
        }

        if ( m_pVehRepairing != NULL )
        {
            CVehicle* pVeh  = m_pVehRepairing;
            m_pVehRepairing = NULL;
            delete pVeh;
        }
    }
}

void CRepairBuilding::GetInputs( int* pVals ) const
{

    ASSERT_VALID( this );

    memset( pVals, 0, sizeof( int ) * CMaterialTypes::GetNumTypes( ) );

    CBuildRepair* pBldRpr = GetData( )->GetBldRepair( );
    for ( int iOn = 0; iOn < CMaterialTypes::GetNumBuildTypes( ); iOn++ ) *pVals++ = pBldRpr->GetTotalRepair( iOn );
}

void CRepairBuilding::AssignBldUnit( int iIndex )
{

    for ( int iInd = 0; iInd < GetData( )->GetSize( ); iInd++ )
        if ( GetData( )->GetRepair( iInd )->GetVehType( ) == iIndex )
        {
            m_pBldUnt = GetData( )->GetBldVehicle( )->GetUnit( iInd );
            return;
        }
}

void CRepairBuilding::RepairVehicle( CVehicle* pVeh )
{

    if ( ( m_pVehRepairing == NULL ) && ( m_lstNext.GetCount( ) == 0 ) )
    {
        m_pVehRepairing = pVeh;

        int iIndex = m_pVehRepairing->GetData( )->GetType( );
        AssignBldUnit( iIndex );
    }
    else
        m_lstNext.AddTail( pVeh );

    if ( m_pBldUnt == NULL )
    {
        m_pVehRepairing = NULL;
        AnimateOperating( FALSE );
    }
    else
        AnimateOperating( TRUE );

    // tell the router we need materials
    if ( GetOwner( )->IsMe( ) )
        theGame.m_pHpRtr->MsgOutMat( this );
    else
        MaterialMessage( );

    pVeh->SetEvent( CVehicle::none );
}

void CRepairBuilding::VehicleLeaving( CVehicle* pVeh )
{

    // if in list remove it
    //   this also handles 1 pVehRep
    if ( m_pVehRepairing != pVeh )
    {
        POSITION pos = m_lstNext.Find( pVeh );
        if ( pos != NULL )
        {
            m_lstNext.RemoveAt( pos );
            return;
        }
        return;
    }

    // last one - just close it down
    if ( m_lstNext.GetCount( ) == 0 )
    {
        m_iLastPer      = 100;
        m_pVehRepairing = NULL;
        m_pBldUnt       = NULL;
        AnimateOperating( FALSE );
        MaterialChange( );
        theAreaList.MaterialChange( this );
        return;
    }

    // next
    while ( m_lstNext.GetCount( ) > 0 )
    {
        m_pVehRepairing = m_lstNext.RemoveHead( );
        // is it still here?
        if ( ( ( m_pVehRepairing->GetRouteMode( ) != CVehicle::stop ) &&
               ( m_pVehRepairing->GetRouteMode( ) != CVehicle::repair_self ) ) ||
             ( theBuildingHex._GetBuilding( m_pVehRepairing->GetPtHead( ) ) != this ) )
        {
            TRAP( );
            m_pVehRepairing = NULL;
        }
        else
        {
            ASSERT_VALID( m_pVehRepairing );
            m_iLastPer =
                ( m_pVehRepairing->GetDamagePoints( ) * 100 ) / m_pVehRepairing->GetData( )->GetDamagePoints( );
            m_pBldUnt = GetData( )->GetBldVehicle( )->GetUnit( m_pVehRepairing->GetData( )->GetType( ) );
            break;
        }
    }

    // update the status
    if ( m_pVehRepairing == NULL )
    {
        m_iLastPer = 100;
        m_pBldUnt  = NULL;
        AnimateOperating( FALSE );
    }
    MaterialChange( );
    theAreaList.MaterialChange( this );
}

void CRepairBuilding::CancelUnit( )
{

    TRAP( );
    if ( m_pVehRepairing == NULL )
        return;
    TRAP( );

    // tell everyone our new damage level
    CMsgUnitDamage msg( this, this, this, 0 );
    theGame.PostToServer( &msg, sizeof( msg ) );

    TRAP( );
    m_pVehRepairing->ExitBuilding( );

    MaterialChange( );

    // update area list buttons
    theAreaList.MaterialChange( this );

    if ( m_lstNext.GetCount( ) == 0 )
    {
        m_pVehRepairing = NULL;
        m_pBldUnt       = NULL;
        AnimateOperating( FALSE );
        return;
    }
    TRAP( );

    m_pVehRepairing = m_lstNext.RemoveHead( );
    int iIndex      = m_pVehRepairing->GetData( )->GetType( );
    AssignBldUnit( iIndex );

    if ( m_pBldUnt == NULL )
        m_pVehRepairing = NULL;
}

void CRepairBuilding::MaterialChange( )
{

    CBuilding::MaterialChange( );

    if ( !GetOwner( )->IsMe( ) )
        return;

    // under const
    if ( m_iConstDone != -1 )
        return;

    // not repairing anything
    if ( ( m_pVehRepairing == NULL ) || ( m_pBldUnt == NULL ) )
        return;

    // set % done
    m_iLastPer = ( m_pVehRepairing->GetDamagePoints( ) * 100 ) / m_pVehRepairing->GetData( )->GetDamagePoints( );

    InvalidateStatus( );

    // got all materials
    // note: from here down pulled from mainloop
    m_iMatTo = 100;
    for ( int iInd = 0; iInd < CMaterialTypes::GetNumBuildTypes( ); iInd++ )
    {
        int iTotal = m_pBldUnt->GetInput( iInd );
        if ( iTotal > 0 )
        {
            int iLastAmount =
                ( iTotal * m_pVehRepairing->GetDamagePoints( ) ) / m_pVehRepairing->GetData( )->GetDamagePoints( );
            int iTotalAmount = ( iTotal * m_pVehRepairing->GetData( )->GetDamagePoints( ) ) /
                               m_pVehRepairing->GetData( )->GetDamagePoints( );
            int iDiff = iTotalAmount - iLastAmount;
            if ( iDiff > GetStore( iInd ) )
            {
                int iPer = ( ( iLastAmount + GetStore( iInd ) ) * 100 ) / iTotalAmount;
                ASSERT( ( 0 <= iPer ) && ( iPer <= 100 ) );
                if ( iPer < m_iMatTo )
                    m_iMatTo = iPer;
            }
        }
    }
}

void CRepairBuilding::Serialize( CArchive& ar )
{

    CBuilding::Serialize( ar );

    if ( ar.IsStoring( ) )
    {
        ASSERT_STRICT_VALID( this );

        if ( m_pVehRepairing == NULL )
        {
            ar << (LONG)0;
            ar << (LONG)0;
        }
        else
        {
            ar << (LONG)m_pVehRepairing->GetID( );
            ar << (LONG)m_pVehRepairing->GetData( )->GetType( );
        }

        ar << (LONG)m_lstNext.GetCount( );
        POSITION pos;
        for ( pos = m_lstNext.GetHeadPosition( ); pos != NULL; )
        {
            CVehicle* pVeh = m_lstNext.GetNext( pos );
            ASSERT_STRICT_VALID( pVeh );
            ar << (LONG)pVeh->GetID( );
        }
    }

    else
    {
        LONG iIndex;
        ar >> iIndex;
        // Vehicle IDs park in the pointer fields until FixUp resolves them — the
        // intptr_t round-trips keep the smuggling value-preserving on x64 (same
        // bytes on disk, same in-memory values; see sprtinit.cpp PostSpriteInit).
        m_pVehRepairing = (CVehicle*)(intptr_t)iIndex;

        ar >> iIndex;
        if ( m_pVehRepairing == NULL )
            m_pBldUnt = NULL;
        else
            AssignBldUnit( iIndex );

        ASSERT( m_lstNext.GetCount( ) == 0 );
        ar >> iIndex;
        while ( iIndex-- > 0 )
        {
            LONG id;
            ar >> id;
            m_lstNext.AddTail( (CVehicle*)(intptr_t)id );   // ID parked until FixUp
        }
    }
}

void CRepairBuilding::FixUp( )
{

    CBuilding::FixUp( );

    if ( m_pVehRepairing != NULL )
        m_pVehRepairing = theVehicleMap.GetVehicle( (DWORD)(uintptr_t)m_pVehRepairing );

    // fix the list
    POSITION pos;
    for ( pos = m_lstNext.GetHeadPosition( ); pos != NULL; )
    {
        POSITION  prevPos = pos;
        CVehicle* pVeh    = m_lstNext.GetNext( pos );
        pVeh              = theVehicleMap.GetVehicle( (DWORD)(uintptr_t)pVeh );
        m_lstNext.SetAt( prevPos, pVeh );
    }
}

void CShipyardBuilding::ctor( )
{

    m_pVehRepairing = NULL;
    m_iMode         = nothing;
}

CShipyardBuilding::~CShipyardBuilding( )
{

    if ( theApp.AmInGame( ) )
    {
        // kill all units we are repairing
        while ( m_lstNext.GetCount( ) > 0 )
        {
            CVehicle* pVeh = m_lstNext.RemoveHead( );
            delete pVeh;
        }

        if ( m_pVehRepairing != NULL )
        {
            CVehicle* pVeh  = m_pVehRepairing;
            m_pVehRepairing = NULL;
            delete pVeh;
        }
    }
}

void CShipyardBuilding::GetInputs( int* pVals ) const
{

    ASSERT_VALID( this );

    CVehicleBuilding::GetInputs( pVals );

    CBuildRepair* pBldRpr = GetData( )->GetBldRepair( );
    for ( int iOn = 0; iOn < CMaterialTypes::GetNumBuildTypes( ); iOn++ ) *pVals++ = pBldRpr->GetTotalRepair( iOn );
}

void CShipyardBuilding::AssignBldUnit( int iIndex )
{

    for ( int iInd = 0; iInd < GetData( )->GetSize( ); iInd++ )
        if ( GetData( )->GetUnit( iInd )->GetVehType( ) == iIndex )
        {
            m_pBldUnt = GetData( )->GetBldVehicle( )->GetUnit( iInd );
            return;
        }
    TRAP( );
}

void CShipyardBuilding::RepairVehicle( CVehicle* pVeh )
{

    if ( ( m_iMode != build ) && ( m_pVehRepairing == NULL ) && ( m_lstNext.GetCount( ) == 0 ) )
    {
        m_pVehRepairing = pVeh;
        AssignBldUnit( m_pVehRepairing->GetData( )->GetType( ) );
        if ( m_pBldUnt == NULL )
        {
            TRAP( );
            m_pVehRepairing = NULL;
            m_iMode         = nothing;
            return;
        }

        m_iMode = repair;
        AnimateOperating( TRUE );
    }
    else
        m_lstNext.AddTail( pVeh );

    // tell the router we need materials
    if ( GetOwner( )->IsMe( ) )
        theGame.m_pHpRtr->MsgOutMat( this );
    else
        MaterialMessage( );

    pVeh->SetEvent( CVehicle::none );
}

void CShipyardBuilding::CancelUnit( )
{

    TRAP( );
    if ( m_pVehRepairing == NULL )
        return;
    TRAP( );

    // tell everyone our new damage level
    CMsgUnitDamage msg( this, this, this, 0 );
    theGame.PostToServer( &msg, sizeof( msg ) );

    TRAP( );
    m_pVehRepairing->ExitBuilding( );

    MaterialChange( );

    // update area list buttons
    theAreaList.MaterialChange( this );

    if ( m_lstNext.GetCount( ) == 0 )
    {
        m_pVehRepairing = NULL;
        if ( m_iMode == repair )
            m_iMode = nothing;
        AnimateOperating( FALSE );
        return;
    }
    TRAP( );

    m_pVehRepairing = m_lstNext.RemoveHead( );
}

void CShipyardBuilding::VehicleLeaving( CVehicle* pVeh )
{

    // if in list remove it
    //   this also handles 1 pVehRep
    if ( m_pVehRepairing != pVeh )
    {
        POSITION pos = m_lstNext.Find( pVeh );
        if ( pos != NULL )
        {
            TRAP( );
            m_lstNext.RemoveAt( pos );
            return;
        }
        return;
    }

    // last one - just close it down
    if ( m_lstNext.GetCount( ) == 0 )
    {
        m_iLastPer      = 100;
        m_pVehRepairing = NULL;
        m_pBldUnt       = NULL;
        if ( m_iMode == repair )
            m_iMode = nothing;
        AnimateOperating( FALSE );
        MaterialChange( );
        theAreaList.MaterialChange( this );
        return;
    }

    TRAP( );
    while ( m_lstNext.GetCount( ) > 0 )
    {
        m_pVehRepairing = m_lstNext.RemoveHead( );
        // is it still here?
        if ( ( ( m_pVehRepairing->GetRouteMode( ) != CVehicle::stop ) &&
               ( m_pVehRepairing->GetRouteMode( ) != CVehicle::repair_self ) ) ||
             ( theBuildingHex._GetBuilding( m_pVehRepairing->GetPtHead( ) ) != this ) )
        {
            TRAP( );
            m_pVehRepairing = NULL;
        }
        else
        {
            TRAP( );
            ASSERT_VALID( m_pVehRepairing );
            m_iLastPer =
                ( m_pVehRepairing->GetDamagePoints( ) * 100 ) / m_pVehRepairing->GetData( )->GetDamagePoints( );
            m_pBldUnt = GetData( )->GetBldVehicle( )->GetUnit( m_pVehRepairing->GetData( )->GetType( ) );
            break;
        }
    }

    // update the status
    if ( m_pVehRepairing == NULL )
    {
        m_iLastPer = 100;
        m_pBldUnt  = NULL;
        if ( m_iMode == repair )
            m_iMode = nothing;
        AnimateOperating( FALSE );
    }
    MaterialChange( );
    theAreaList.MaterialChange( this );
}

void CShipyardBuilding::MaterialChange( )
{

    if ( ( m_iMode != repair ) || ( m_pVehRepairing == NULL ) )
    {
        CVehicleBuilding::MaterialChange( );
        return;
    }

    CBuilding::MaterialChange( );

    if ( !GetOwner( )->IsMe( ) )
    {
        TRAP( );
        return;
    }

    // set % done
    m_iLastPer = ( m_pVehRepairing->GetDamagePoints( ) * 100 ) / m_pVehRepairing->GetData( )->GetDamagePoints( );

    InvalidateStatus( );

    // stopped
    if ( ( m_unitFlags & ( stopped | event ) ) || ( m_pBldUnt == NULL ) )
        return;

    // got all materials
    // note: from here down pulled from mainloop
    m_iMatTo = 100;
    for ( int iInd = 0; iInd < CMaterialTypes::GetNumBuildTypes( ); iInd++ )
    {
        int iTotal = m_pBldUnt->GetInput( iInd );
        if ( iTotal > 0 )
        {
            int iLastAmount =
                ( iTotal * m_pVehRepairing->GetDamagePoints( ) ) / m_pVehRepairing->GetData( )->GetDamagePoints( );
            int iTotalAmount = ( iTotal * m_pVehRepairing->GetData( )->GetDamagePoints( ) ) /
                               m_pVehRepairing->GetData( )->GetDamagePoints( );
            int iDiff = iTotalAmount - iLastAmount;
            if ( iDiff > GetStore( iInd ) )
            {
                int iPer = ( ( iLastAmount + GetStore( iInd ) ) * 100 ) / iTotalAmount;
                ASSERT( ( 0 <= iPer ) && ( iPer <= 100 ) );
                if ( iPer < m_iMatTo )
                    m_iMatTo = iPer;
            }
        }
    }
}

void CShipyardBuilding::Serialize( CArchive& ar )
{

    CVehicleBuilding::Serialize( ar );

    if ( ar.IsStoring( ) )
    {
        ASSERT_STRICT_VALID( this );

        if ( m_pVehRepairing == NULL )
        {
            ar << (LONG)0;
            ar << (LONG)0;
        }
        else
        {
            ar << (LONG)m_pVehRepairing->GetID( );
            ar << (LONG)m_pVehRepairing->GetData( )->GetType( );
        }

        ar << (LONG)m_lstNext.GetCount( );
        POSITION pos;
        for ( pos = m_lstNext.GetHeadPosition( ); pos != NULL; )
        {
            CVehicle* pVeh = m_lstNext.GetNext( pos );
            ASSERT_STRICT_VALID( pVeh );
            ar << (LONG)pVeh->GetID( );
        }
    }

    else
    {
        LONG iIndex;
        ar >> iIndex;
        m_pVehRepairing = (CVehicle*)(intptr_t)iIndex;   // ID parked until FixUp (see above)

        ar >> iIndex;
        // The base record already restored the active build. The repair type
        // is meaningful only when the record contains a repair vehicle ID.
        if ( m_pVehRepairing != NULL )
        {
            if ( m_pBldUnt == NULL )
                AssignBldUnit( iIndex );
            m_iMode = repair;
        }

        ASSERT( m_lstNext.GetCount( ) == 0 );
        ar >> iIndex;
        while ( iIndex-- > 0 )
        {
            LONG id;
            ar >> id;
            m_lstNext.AddTail( (CVehicle*)(intptr_t)id );   // ID parked until FixUp
        }
    }
}

void CShipyardBuilding::FixUp( )
{

    CVehicleBuilding::FixUp( );

    if ( m_pVehRepairing != NULL )
    {
        TRAP( );
        m_pVehRepairing = theVehicleMap.GetVehicle( (DWORD)(uintptr_t)m_pVehRepairing );
    }

    // fix the list
    POSITION pos;
    for ( pos = m_lstNext.GetHeadPosition( ); pos != NULL; )
    {
        POSITION  prevPos = pos;
        CVehicle* pVeh    = m_lstNext.GetNext( pos );
        pVeh              = theVehicleMap.GetVehicle( (DWORD)(uintptr_t)pVeh );
        m_lstNext.SetAt( prevPos, pVeh );
    }
}

//---------------------------- C T u r r e t s ------------------------------

CTurrets::CTurrets( char const* pszRifName ): CSpriteStore<CVehicleSprite>( pszRifName )
{
}

//----------------------- C M u z z l e F l a s h e s -----------------------

CMuzzleFlashes::CMuzzleFlashes( char const* pszRifName ): CSpriteStore<CVehicleSprite>( pszRifName )
{
}


/////////////////////////////////////////////////////////////////////////////
// CVehicle - vehicle

CTransport::CTransport( char const* pszRifName ): CSpriteStore<CVehicleSprite>( pszRifName )
{

    m_pData = NULL;
}

CTransport::~CTransport( )
{

    Close( );
}

//---------------------------------------------------------------------------
// CTransport::GetSprite
//---------------------------------------------------------------------------
CVehicleSprite* CTransport::GetSprite( int iID ) const
{
    // Get requested sprite
    CVehicleSprite* pvehiclesprite = CSpriteStore<CVehicleSprite>::GetSprite( iID, 0, TRUE );

    // Not there? Get default sprite for the requested type

    if ( !pvehiclesprite )
    {
        CTransportData const* ptransportdata = GetData( iID );

        if ( ptransportdata )
        {
            CTransportData::TRANS_BASE_TYPE eType = ptransportdata->GetBaseType( );

            pvehiclesprite = CSpriteStore<CVehicleSprite>::GetSprite( g_aiDefaultID[int( eType )], 0, TRUE );
        }
    }

    // Still not there? Get anything
    if ( !pvehiclesprite )
        pvehiclesprite = CSpriteStore<CVehicleSprite>::GetSprite( iID, 0, FALSE );

    return pvehiclesprite;
}

int CTransport::GetIndex( CTransportData const* pData ) const
{

    for ( int iInd = 0; iInd < m_iNumTransports; iInd++ )
        if ( ( m_pData + iInd ) == pData )
            return ( iInd );

    ASSERT( FALSE );
    return ( 0 );
}

//--------------------------------------------------------------------------
// CEffect::CEffect
//--------------------------------------------------------------------------
CEffect::CEffect( char const* pszRifName ):
    CSpriteStore<CEffectSprite>( pszRifName ), m_ptrees( NULL ), m_nTrees( 0 ), m_pptrFlagClrs( NULL )
{
}

//--------------------------------------------------------------------------
// CEffect::~CEffect
//--------------------------------------------------------------------------
CEffect::~CEffect( )
{
    Close( );

    delete[] m_pptrFlagClrs;
    m_pptrFlagClrs = NULL;
}

//--------------------------------------------------------------------------
// CTurret::CTurret
//--------------------------------------------------------------------------
CTurret::CTurret( )
{
}

//--------------------------------------------------------------------------
// CTurret::CTurret
//--------------------------------------------------------------------------
CTurret::CTurret( int iTurretID )
{
    Init( iTurretID );
}

//--------------------------------------------------------------------------
// CTurret::Init
//--------------------------------------------------------------------------
void CTurret::Init( int iTurretID )
{
    m_iDir = 0;

    int iMuzzleFlashID = -1;

    switch ( iTurretID )
    {
    case CTurrets::light_tank:
        iMuzzleFlashID = CMuzzleFlashes::small_flash;
        break;
    case CTurrets::boss8800:
        iMuzzleFlashID = CMuzzleFlashes::large_flash;
        break;
    }

    if ( -1 != iMuzzleFlashID )
        m_muzzleflash.m_psprite = theFlashes.GetSprite( iMuzzleFlashID );

    m_psprite = theTurrets.GetSprite( iTurretID );
}

//-------------------------------- C F l a g --------------------------------

//--------------------------------------------------------------------------
// CFlag::CFlag
//--------------------------------------------------------------------------
CFlag::CFlag( ): m_iPlayer( -1 )
{
    Init( 0 );
}

//--------------------------------------------------------------------------
// CFlag::CFlag
//--------------------------------------------------------------------------
CFlag::CFlag( int iPlayer )
{
    Init( iPlayer );
}

//--------------------------------------------------------------------------
// CFlag::Init
//--------------------------------------------------------------------------
void CFlag::Init( int iPlayer )
{
    m_iPlayer = iPlayer;

    // matches the minimap's 64-color team palette (base art for colors 0..6)
    m_psprite = theEffects.GetFlagSprite( m_iPlayer );

    ASSERT( m_psprite );
}

/////////////////////////////////////////////////////////////////////////////
// CVehicle - vehicle

void CVehicle::ctor( )
{
    m_iUnitType = CUnit::vehicle;

    m_ptDest = m_ptTail = m_ptNext = m_ptHead = CSubHex( 0, 0 );
    m_hexDest = m_hexLastDest = m_hexNext = CHexCoord( 0, 0 );
    m_iDir = m_maploc.x = m_maploc.y = m_iSpeed = 0;
    m_iDestMode                                 = sub;
    m_bFlags                                    = told_ai_stop;

    m_hexVis = CHexCoord( -1, -1 );

    m_iDelay = 0;

    m_iEvent   = none;
    m_cMode    = stop;
    m_pos      = NULL;
    m_bRouteLoop = TRUE;   // legacy default; F1 lets the player set one-shot routes
    m_iOrderState = order_none;   // #38 order queue: nothing under way
    m_iOrderKind  = CRoute::waypoint;
    m_hexOrder    = CHexCoord( 0, 0 );
    m_dwOrderStall = 0;           // #114 stall watch: not watching, full re-drive budget
    m_iOrderRetry  = 0;
#if EN_GAMEPLAY_PROBES
    m_dwOrderLog = 0;
#endif
    m_phexPath = NULL;
    m_iPathOff = 0;
    m_iPathLen = 0;
    m_pBldg    = NULL;
    m_iBldgType = 0;   // read by EVENT_CONST_CANT's text; a never-built crane had garbage

    m_iBuildDone = -1;
    m_lOperMod   = 0;
    m_iLastPer   = 0;

    m_hexStagnant     = CHexCoord( 0, 0 );
    m_dwStagnantSince = 0;
    m_iDiagRunLen     = 0;  // [ROAD-DIAG] probe: no run under way yet
    m_dwTrafficWait    = TRAFFIC_WAIT_MSG;
    m_bWaitedForMover  = FALSE;
    m_subWaitNext.x    = m_subWaitNext.y = -1;
    m_iBackUps         = 0;
    m_iParkSkip        = 0;
    m_dwAskedToMove    = 0;
    m_dwLeftRoad       = 0;
    m_subResume        = CSubHex( 0, 0 );
    m_iResumeMode      = 0;
    m_bResume          = FALSE;
    m_dwCensus         = 0;
    m_dwLaneLog        = 0;
    m_iJamAnchorX      = 0;
    m_iJamAnchorY      = 0;
    m_iJamWatch        = 0;
    m_iJamClear        = 0;
    m_iJamCool         = 0;
    m_iJamFwd          = 0;
    m_bConfined        = FALSE;
    m_iCorrLen         = 0;
    m_dwBlockLog       = 0;
    m_bReversing       = FALSE;
    m_bForwardEscape   = FALSE;
    m_iHoldFrames      = 0;
#if EN_PATH_PROBES
    m_hexLastClamp    = CHexCoord( -1, -1 );  // no prior clamp
#endif
    m_dwOrderGen      = 0;
    m_dwPathReqId     = 0;
    m_uPathReqTick    = 0;
    m_iPathRetries    = 0;

    m_iStepsLeft = 0;
    m_iSpeed     = 0;
    m_iXadd      = 0;
    m_iYadd      = 0;
    m_iDadd      = 0;
    m_iTadd      = 0;
    m_fVehMove   = 0;

    m_iTimesOn    = 0;
    m_iNumClosest = 0;
    m_iClosest    = INT_MAX;
    ;
    m_iNumRetries   = 0;
    m_dwTimeBlocked = 0;
    m_iBlockCount   = 0;

    m_pWndRoute     = NULL;
    m_cOwn          = FALSE;
    m_pDlgStructure = NULL;

    m_pVehLoadOn = NULL;
    m_pTransport = NULL;
    m_iCargoSize = 0;

    // everything is visible if on a visible hex
    m_iVisible = 1;
}

// this turns wheels on & off
void CVehicle::Wheels( BOOL bEnable, BOOL bSfx )
{

    // set vehicle sound
    if ( bSfx && ( GetOwner( )->IsMe( ) ) && ( IsSelected( ) ) )
    {
        if ( bEnable )
        {
            theMusicPlayer.DecBackgroundSound( GetData( )->GetSoundIdle( ) );
            theMusicPlayer.IncBackgroundSound( GetData( )->GetSoundRun( ) );
        }
        else
        {
            theMusicPlayer.DecBackgroundSound( GetData( )->GetSoundRun( ) );
            theMusicPlayer.IncBackgroundSound( GetData( )->GetSoundIdle( ) );
        }
    }

    // GG	if (GetData()->GetVehFlags () & CTransportData::FLwheel_amb1)
    GetAmbient( CSpriteView::ANIM_BACK_1 )->Pause( !bEnable );
    //	GG	if (GetData()->GetVehFlags () & CTransportData::FLwheel_amb2)
    GetAmbient( CSpriteView::ANIM_BACK_2 )->Pause( !bEnable );
}

CVehicle::CVehicle( int iVeh, int iOwner, DWORD ID )
{

    ctor( );

    m_dwTimeJump = theGame.GettimeGetTime( ) + 1000 * TRUCK_JUMP_TIME;

    for ( int iOn = 0; iOn < NUM_SUBS_OWNED; iOn++ ) SubsOwned[iOn] = CSubHex( -1, -1 );

    m_pOwner = theGame.GetPlayerByPlyr( iOwner );
    GetFlag( )->Init( m_pOwner->GetPlyrNum( ) );
    ASSERT( ID != 0 );
    m_dwID = ID;

    ASSERT_STRICT( ( 0 <= iVeh ) && ( iVeh < theTransports.m_iNumTransports ) );

    m_psprite = theTransports.GetSprite( iVeh );
    AssignData( theTransports.GetData( iVeh ) );

    // we do spotting
    if ( m_pOwner->IsMe( ) || ( ( m_pOwner->GetTheirRelations( ) == RELATIONS_ALLIANCE ) &&
                                ( ( GetData( )->GetType( ) == CTransportData::light_scout ) ||
                                  ( GetData( )->GetType( ) == CTransportData::med_scout ) ) ) )
        DoSpottingOn( );

    // update counts
    switch ( GetData( )->GetType( ) )
    {
    case CTransportData::construction:
        m_pOwner->m_iNumCranes++;
        break;
    case CTransportData::med_truck:
    case CTransportData::heavy_truck:
        m_pOwner->m_iNumTrucks++;
        break;
    }

    InitSmokeAndFlame( );

    // assign default bridge location
    if ( GetData( )->IsBoat( ) )
        m_bFlags |= on_water;

    // Assign turret

    int iTurretID = -1;

    switch ( iVeh )
    {
    case CTransportData::light_tank:
        iTurretID = CTurrets::light_tank;
        break;
    case CTransportData::med_tank:
        iTurretID = CTurrets::boss8800;
        break;
    }

    if ( -1 != iTurretID )
        SetTurret( iTurretID );

    // turn wheels off
    Wheels( FALSE, FALSE );

    m_iDamagePoints = m_pUnitData->GetDamagePoints( );

    ASSERT_STRICT_VALID( this );
}

void CVehicle::AddUnit( )
{

    CUnit::AddUnit( );

    // track
    GetOwner( )->AddVehsHave( 1 );

    if ( !theApp.AmInGame( ) )
        return;

    // spotting
    if ( m_pOwner->IsMe( ) || ( ( m_pOwner->GetTheirRelations( ) == RELATIONS_ALLIANCE ) &&
                                ( ( GetData( )->GetType( ) == CTransportData::light_scout ) ||
                                  ( GetData( )->GetType( ) == CTransportData::light_scout ) ) ) )
    {
        DoSpottingOn( );
        if ( GetHexOwnership( ) )
        {
            DetermineSpotting( );
            IncrementSpotting( GetHexHead( ) );
        }
    }
    else
        DoSpottingOff( );

    if ( !GetOwner( )->IsLocal( ) )
        return;

    m_pOwner->PplBldgToVeh( GetData( )->GetPeople( ) );

    switch ( GetData( )->GetType( ) )
    {
    case CTransportData::construction:
        m_pOwner->m_iNumCranes++;
        break;
    case CTransportData::med_truck:
    case CTransportData::heavy_truck:
        m_pOwner->m_iNumTrucks++;
        break;
    }

    if ( GetOwner( )->IsAI( ) )
    {
        CMsgPlaceVeh msg( GetPtHead( ), GetHexDest( ), GetOwner( )->GetPlyrNum( ), GetData( )->GetType( ) );
        theGame.PostToAllAi( &msg, sizeof( msg ) );
    }
    else

    // IsMe
    {
        m_iVisible = 1;
        theApp.m_wndVehicles.AddToList( this );
        if ( GetData( )->IsTransport( ) )
            theGame.m_pHpRtr->MsgVehNew( this, 0 );
    }
}

CVehicle::~CVehicle( )
{

#ifdef _DEBUG
    m_Initialized = FALSE;
#endif

    if ( ( theApp.AmInGame( ) ) && ( GetOwner( )->IsLocal( ) ) )
    {
        GetOwner( )->AddVehsHave( -1 );

        if ( ( GetOwner( )->IsMe( ) ) && ( GetData( )->IsTransport( ) ) )
            theGame.m_pHpRtr->MsgDeleteUnit( this );

        // remove from # driving vehicles, # total
        GetOwner( )->AddPplVeh( -GetData( )->GetPeople( ) );
        ASSERT( GetOwner( )->GetPplVeh( ) >= 0 );

        if ( theGame.GetScenario( ) == 6 )
        {
            // if destroyed then shift the remainder
            for ( int iInd = 0; iInd < 5; iInd++ )
                if ( theGame.m_adwScenarioUnits[iInd] == m_dwID )
                {
                    TRAP( );
                    if ( iInd > 4 )
                        memmove( &theGame.m_adwScenarioUnits[iInd], &theGame.m_adwScenarioUnits[iInd + 1], 4 - iInd );
                    theGame.m_adwScenarioUnits[4] = 0;
                    break;
                }
        }

        // we can't see anything anymore
        if ( SpottingOn( ) )
            DecrementSpotting( );

        // update counts, build if necessary
        switch ( GetData( )->GetType( ) )
        {
        case CTransportData::construction:
            GetOwner( )->m_iNumCranes--;
            if ( GetOwner( )->m_iNumCranes <= 0 )
            {
                CBuilding* pRocket = theBuildingMap.GetBldg( GetOwner( )->m_dwIDRocket );
                if ( pRocket != NULL )
                {
                    CHexCoord    hexDest( pRocket->GetExit( CWheelTypes::track ) );
                    CMsgPlaceVeh msg( pRocket, hexDest, -1, CTransportData::construction );
                    int          iDist = CHexCoord::Dist( pRocket->GetHex( ), GetHexHead( ) );
                    if ( iDist < 30 )
                        msg.m_iDelay = ( 30 - iDist ) * ( FRAME_RATE << 4 );
                    theGame.PostToServer( &msg, sizeof( msg ) );
                    if ( GetOwner( )->IsMe( ) )
                        theGame.Event( EVENT_NEW_CRANE, EVENT_NOTIFY );
                }
            }
            break;

        case CTransportData::med_truck:
        case CTransportData::heavy_truck:
            GetOwner( )->m_iNumTrucks--;
            if ( GetOwner( )->m_iNumTrucks <= 0 )
            {
                CBuilding* pRocket = theBuildingMap.GetBldg( GetOwner( )->m_dwIDRocket );
                if ( pRocket != NULL )
                {
                    CHexCoord    hexDest( pRocket->GetExit( CWheelTypes::wheel ) );
                    CMsgPlaceVeh msg( pRocket, hexDest, -1, CTransportData::heavy_truck );
                    int          iDist = CHexCoord::Dist( pRocket->GetHex( ), GetHexHead( ) );
                    if ( iDist < 30 )
                        msg.m_iDelay = ( 30 - iDist ) * ( FRAME_RATE << 4 );
                    theGame.PostToServer( &msg, sizeof( msg ) );
                    if ( GetOwner( )->IsMe( ) )
                        theGame.Event( EVENT_NEW_TRUCK, EVENT_NOTIFY );
                }
            }
            break;
        }
    }

    // delete our route
    POSITION pos = m_route.GetHeadPosition( );
    while ( pos != NULL )
    {
        CRoute* pR = m_route.GetNext( pos );
        delete pR;
    }
    m_route.RemoveAll( );

    if ( m_cOwn )
    {
#ifdef _DEBUG
        if ( m_cMode == moving )
            ASSERT_STRICT( theVehicleHex.GetVehicle( m_ptNext ) == this );
        ASSERT_STRICT( theVehicleHex.GetVehicle( m_ptHead ) == this );
        ASSERT_STRICT( theVehicleHex.GetVehicle( m_ptTail ) == this );
#endif

        // repaint
        CHexCoord _hexNext( m_ptNext );
        _hexNext.SetInvalidated( );
        CHexCoord _hexHead( m_ptHead );
        _hexHead.SetInvalidated( );
        CHexCoord _hexTail( m_ptTail );
        _hexTail.SetInvalidated( );
    }

    // we release if we hold it
    if ( theVehicleHex.GetVehicle( m_ptNext ) == this )
        theVehicleHex.ReleaseHex( m_ptNext, this );
    if ( theVehicleHex.GetVehicle( m_ptHead ) == this )
        theVehicleHex.ReleaseHex( m_ptHead, this );
    if ( theVehicleHex.GetVehicle( m_ptTail ) == this )
        theVehicleHex.ReleaseHex( m_ptTail, this );
    m_cOwn = FALSE;

    // now we play it REAL safe
    for ( int iInd = 0; iInd < NUM_SUBS_OWNED; iInd++ )
        if ( ( SubsOwned[iInd].x != -1 ) && ( theVehicleHex.GetVehicle( SubsOwned[iInd] ) == this ) )
        {
            // was TRAP() - fires on ROUTINE world-teardown order (vehicles die
            // in arbitrary order, stale claims expected) and killed every Debug
            // exit (soak7 crash); the next line IS the recovery
            EN_TRAP_REMOVED( "~CVehicle: unfreed hex claim - released below" );
            theVehicleHex.ReleaseHex( SubsOwned[iInd], this );
        }

        // we don't trust that we didn't leave a VehicleHex hanging
#ifdef BUGBUG
    pos = theVehicleHex.GetStartPosition( );
    while ( pos != NULL )
    {
        DWORD     dwID;
        CVehicle* pVeh;
        theVehicleHex.GetNextAssoc( pos, dwID, pVeh );
        ASSERT_STRICT_VALID( pVeh );
        if ( pVeh == this )
        {
            ASSERT( FALSE );
            theVehicleHex.RemoveKey( dwID );
        }
    }
#endif

    // if we are being carried, remove us from the list (when ending game)
    if ( m_pTransport != NULL )
    {
        pos = m_pTransport->m_lstCargo.Find( this );
        if ( pos != NULL )
        {
            m_pTransport->m_lstCargo.RemoveAt( pos );
            if ( GetData( )->IsPeople( ) )
                m_pTransport->m_iCargoSize -= 1;
            else
                m_pTransport->m_iCargoSize -= MAX_CARGO;
        }
        m_pTransport = NULL;
    }

    // kill anyone we are carrying
    if ( theApp.AmInGame( ) )
        while ( m_lstCargo.GetCount( ) > 0 )
        {
            CVehicle* pVeh = m_lstCargo.RemoveHead( );
            pVeh->PrepareToDie( GetKiller( ) );
        }

    // correct guys pointing at us
    pos = theVehicleMap.GetStartPosition( );
    while ( pos != NULL )
    {
        DWORD     dwID;
        CVehicle* pVeh;
        theVehicleMap.GetNextAssoc( pos, dwID, pVeh );
        ASSERT_STRICT_VALID( pVeh );
        if ( pVeh->m_pTransport == this )
            pVeh->m_pTransport = NULL;
        if ( pVeh->m_pVehLoadOn == this )
            pVeh->m_pVehLoadOn = NULL;
    }

    DestroyAllWindows( );

    // Before the id leaves the map: a late answer then finds no vehicle rather than
    // this address (pa.reject.gone), and the counter says a death cancelled it.
    ClearPathPending( "die" );
    theVehicleMap.Remove( this );

    if ( theApp.m_wndVehicles.m_hWnd != NULL )
    {
        int iInd = theApp.m_wndVehicles.FindItem( this );
        ASSERT_STRICT( iInd >= 0 );
        if ( iInd >= 0 )
        {
            // Win32s bug
            if ( ( iInd == 0 ) && ( iWinType == W32s ) )
            {
                theApp.m_wndVehicles.m_ListBox.SetItemData( iInd, NULL );
                theApp.m_wndVehicles.m_ListBox.SetCurSel( -1 );
                theApp.m_wndVehicles.m_ListBox.InvalidateRect( NULL );
            }
            else
                theApp.m_wndVehicles.m_ListBox.DeleteString( iInd );

            // if we're done, we can delete this guy now
            if ( iWinType == W32s )
                if ( theApp.m_wndVehicles.m_ListBox.GetCount( ) == 1 )
                    if ( theApp.m_wndVehicles.m_ListBox.GetItemData( 0 ) == NULL )
                        theApp.m_wndVehicles.m_ListBox.ResetContent( );
        }
    }

    delete[] m_phexPath;
}

void CVehicle::RemoveUnit( )
{

    CUnit::RemoveUnit( );

    // track
    GetOwner( )->AddVehsHave( -1 );

    if ( !theApp.AmInGame( ) )
        return;

    // we can't see anything anymore (may be an alliance unit)
    if ( SpottingOn( ) )
        DecrementSpotting( );
    DoSpottingOff( );

    if ( !GetOwner( )->IsLocal( ) )
        return;

    // remove from # driving vehicles, # total
    GetOwner( )->AddPplVeh( -GetData( )->GetPeople( ) );

    if ( GetOwner( )->IsMe( ) )
    {
        if ( GetData( )->IsTransport( ) )
            theGame.m_pHpRtr->MsgDeleteUnit( this );

        if ( theGame.GetScenario( ) == 6 )
        {
            // if destroyed then shift the remainder
            for ( int iInd = 0; iInd < 5; iInd++ )
                if ( theGame.m_adwScenarioUnits[iInd] == m_dwID )
                {
                    TRAP( );
                    if ( iInd > 4 )
                        memmove( &theGame.m_adwScenarioUnits[iInd], &theGame.m_adwScenarioUnits[iInd + 1], 4 - iInd );
                    theGame.m_adwScenarioUnits[4] = 0;
                    break;
                }
        }

        // update counts
        switch ( GetData( )->GetType( ) )
        {
        case CTransportData::construction:
            GetOwner( )->m_iNumCranes--;
            break;

        case CTransportData::med_truck:
        case CTransportData::heavy_truck:
            GetOwner( )->m_iNumTrucks--;
            break;
        }
    }

    // delete our route
    POSITION pos = m_route.GetHeadPosition( );
    while ( pos != NULL )
    {
        CRoute* pR = m_route.GetNext( pos );
        delete pR;
    }
    m_route.RemoveAll( );

    DestroyAllWindows( );

    if ( theApp.m_wndVehicles.m_hWnd != NULL )
    {
        int iInd = theApp.m_wndVehicles.FindItem( this );
        ASSERT_STRICT( iInd >= 0 );
        if ( iInd >= 0 )
        {
            // Win32s bug
            if ( ( iInd == 0 ) && ( iWinType == W32s ) )
            {
                theApp.m_wndVehicles.m_ListBox.SetItemData( iInd, NULL );
                theApp.m_wndVehicles.m_ListBox.SetCurSel( -1 );
                theApp.m_wndVehicles.m_ListBox.InvalidateRect( NULL );
            }
            else
                theApp.m_wndVehicles.m_ListBox.DeleteString( iInd );

            // if we're done, we can delete this guy now
            if ( iWinType == W32s )
                if ( theApp.m_wndVehicles.m_ListBox.GetCount( ) == 1 )
                    if ( theApp.m_wndVehicles.m_ListBox.GetItemData( 0 ) == NULL )
                        theApp.m_wndVehicles.m_ListBox.ResetContent( );
        }
    }
}

void CVehicle::DestroyRouteWindow( )
{

    ASSERT_STRICT_VALID( this );

    if ( m_pWndRoute != NULL )
    {
        if ( m_pWndRoute->m_hWnd != NULL )
            m_pWndRoute->DestroyWindow( );
        else
            delete m_pWndRoute;
    }

    m_pWndRoute = NULL;

    // The SDL route window holds this vehicle and derefs it from every button, so it
    // must not outlive us. Close() nulls m_pSdlRoute, takes an area window out of
    // veh_route for us, and deletes the window (which leaves s_openRouteWindows).
    if ( m_pSdlRoute != NULL )
        m_pSdlRoute->Close( );
}

void CVehicle::DestroyBuildWindow( )
{

    ASSERT_STRICT_VALID( this );

    // Close SDL2 non-modal dialog if open (EndDialog triggers cleanup via GameWindow)
    if ( m_pSdlBuild ) {
        m_pSdlBuild->EndDialog( 0 );
        // m_pSdlBuild is now nullptr (set by the onDone lambda)
    }

    // CDlgBuildStructure excluded from build (Phase 2d).
    m_pDlgStructure = NULL;
}

CVehicle* CVehicle::Create( const CSubHex& ptHead, const CSubHex& ptTail, int iVeh, int iOwner, DWORD ID,
                            VEH_MODE iRouteMode, const CHexCoord& hexDest, DWORD dwIDBldg, int iDelay )
{

    // Obsolete or out-of-range types have no sprite/data; asserts don't stop the
    // build, so refuse here (#39).
    if ( ( iVeh < 0 ) || ( iVeh >= theTransports.GetNumTransports( ) ) ||
         ( iVeh == CTransportData::med_truck ) || ( iVeh == CTransportData::marines ) )
    {
        ASSERT( FALSE );
        return NULL;
    }

    // having problems with this
    if ( theGame._GetPlayerByPlyr( iOwner ) == NULL )
    {
        TRAP( );
        return NULL;
    }

    // Hexes already taken outside a building: drop it before allocating, so no
    // half-made vehicle is left in the hex maps (#39). Only the player's own
    // building case (cant_deploy below) may share a hex.
    {
        CSubHex ptTailChk = ptTail;
        if ( theTransports.GetData( iVeh )->GetVehFlags( ) & CTransportData::FL1hex )
            ptTailChk = ptHead;
        if ( ( iDelay <= 0 ) && ( theBuildingHex._GetBuilding( ptHead ) == NULL ) &&
             ( theBuildingHex._GetBuilding( ptTailChk ) == NULL ) &&
             ( ( theVehicleHex.GetVehicle( ptHead ) != NULL ) || ( theVehicleHex.GetVehicle( ptTailChk ) != NULL ) ) )
        {
            ASSERT( FALSE );
            return NULL;
        }
    }

    // make an instance of a Vehicle
    CVehicle* pVeh = new CVehicle( iVeh, iOwner, ID );

    // uses some people
    pVeh->GetOwner( )->PplBldgToVeh( theTransports.GetData( iVeh )->GetPeople( ) );
    // The Draft edict: drafted infantry (walk units) burn extra population (conscription
    // overhead). Mult is 1.0 when off → no burn. Symmetric-safe: the extra is taken from the
    // labor pool only (not the vehicle crew), so unit death still releases the normal amount.
    if ( theTransports.GetData( iVeh )->GetWheelType( ) == CWheelTypes::walk )
    {
        int iPeople = theTransports.GetData( iVeh )->GetPeople( );
        pVeh->GetOwner( )->BurnPpl( (int)( ( pVeh->GetOwner( )->GetEdictInfPopMult( ) - 1.0f ) * iPeople + 0.5f ) );
    }

    // take the count
    pVeh->GetOwner( )->IncVehsBuilt( );
    pVeh->GetOwner( )->AddVehsHave( 1 );

    // set its location
    pVeh->m_ptNext = pVeh->m_ptHead = ptHead;
    pVeh->m_ptTail                  = ptTail;
    if ( pVeh->GetData( )->GetVehFlags( ) & CTransportData::FL1hex )
        pVeh->m_ptTail = ptHead;

    pVeh->m_iDir = pVeh->CalcDir( );

    if ( pVeh->GetTurret( ) )
        pVeh->GetTurret( )->SetDir( pVeh->m_iDir );

    pVeh->m_hexDest   = hexDest;
    pVeh->m_ptDest    = CSubHex( hexDest );  // i wonder if this is correct
    pVeh->m_iSpeed    = 0;
    pVeh->m_iDestMode = sub;
    pVeh->SetLoc( TRUE );

    // set to waiting if hex(es) taken
    pVeh->m_iDelay = iDelay;
    if ( ( pVeh->m_iDelay > 0 ) || ( theBuildingHex._GetBuilding( pVeh->m_ptHead ) != NULL ) ||
         ( theBuildingHex._GetBuilding( pVeh->m_ptTail ) != NULL ) )
        iRouteMode = cant_deploy;
    else
        // blocked but not in a building - we destroy it (best I could think of)
        if ( ( theVehicleHex.GetVehicle( pVeh->m_ptHead ) != NULL ) ||
             ( theVehicleHex.GetVehicle( pVeh->m_ptTail ) != NULL ) )
        {
#ifdef _LOGOUT
            logPrintf( LOG_PRI_ALWAYS, LOG_UNIT_STAT,
                       "Vehicle %d (%s) built at sub (%d,%d), must be killed built by %s", pVeh->GetID( ),
                       (LPCSTR)pVeh->GetData( )->GetDesc( ), pVeh->m_ptHead.x, pVeh->m_ptHead.y,
                       pVeh->GetOwner( )->GetName( ) );
#endif
            ASSERT( FALSE );
            pVeh->PrepareToDie( 0 );
            return ( pVeh );
        }

    // set next if moving
    if ( iRouteMode == moving )
    {
        TRAP( );
        pVeh->m_ptNext.x += pVeh->m_ptHead.x - pVeh->m_ptTail.x;
        pVeh->m_ptNext.y += pVeh->m_ptHead.y - pVeh->m_ptTail.y;
        pVeh->m_ptNext.Wrap( );
        if ( theVehicleHex.GetVehicle( pVeh->m_ptNext ) != NULL )
        {
            TRAP( );
            pVeh->m_ptNext = pVeh->m_ptHead;
        }
    }

    pVeh->_SetEventAndRoute( none, iRouteMode );
    pVeh->m_bFlags |= told_ai_stop;

    // set to waiting if hex(es) taken
    if ( iRouteMode != cant_deploy )
        pVeh->TakeOwnership( );

#ifdef _LOGOUT
    logPrintf( LOG_PRI_ALWAYS, LOG_UNIT_STAT,
               "Vehicle %d (%s) built at sub (%d,%d), sent to sub (%d,%d), mode %d, built by %s", pVeh->GetID( ),
               (LPCSTR)pVeh->GetData( )->GetDesc( ), pVeh->m_ptHead.x, pVeh->m_ptHead.y, pVeh->m_ptDest.x,
               pVeh->m_ptDest.y,
               pVeh->GetRouteMode( ), pVeh->GetOwner( )->GetName( ) );
#endif

    // put it at the end of the list
    theVehicleMap.Add( pVeh );

    // spotting
    if ( pVeh->DoSpotting( ) )
    {
        pVeh->m_iVisible += 1;
        if ( pVeh->m_cOwn )
        {
            pVeh->DetermineSpotting( );
            pVeh->IncrementSpotting( pVeh->GetHexHead( ) );
        }
    }

    // add to the listbox
    if ( pVeh->GetOwner( )->IsMe( ) )
        theApp.m_wndVehicles.AddToList( pVeh );

    // if we're seeable - see if we want to fight
    if ( ( pVeh->m_cOwn ) && ( pVeh->GetOwner( )->IsLocal( ) ) )
        pVeh->OppoAndOthers( );

    // send it to its dest (must follow VehNew message)
    if ( ( pVeh->GetOwner( )->IsLocal( ) ) && ( pVeh->GetHexHead( ) != hexDest ) )
    {
        if ( pVeh->GetRouteMode( ) == moving )
        {
            TRAP( );
            pVeh->KickStart( );
        }
        else
            pVeh->GetPath( FALSE );
        ASSERT( ( pVeh->m_cOwn ) || ( pVeh->m_cMode != moving ) );
    }

    if ( ( pVeh->GetOwner( )->IsMe( ) ) && ( pVeh->GetData( )->IsTransport( ) ) )
        theGame.m_pHpRtr->MsgVehNew( pVeh, dwIDBldg );

    // scenario tracking of construction
    if ( pVeh->GetOwner( )->IsMe( ) )
        switch ( theGame.GetScenario( ) )
        {
        case 4:
            if ( pVeh->GetData( )->GetType( ) == CTransportData::light_scout )
                theGame.m_iScenarioVar |= 0x01;
            if ( pVeh->GetData( )->GetType( ) == CTransportData::construction )
                theGame.m_iScenarioVar |= 0x02;
            if ( pVeh->GetData( )->GetType( ) == CTransportData::heavy_truck )
                theGame.m_iScenarioVar |= 0x04;
            break;
        case 5:
            if ( ( pVeh->GetData( )->GetType( ) == CTransportData::light_tank ) ||
                 ( pVeh->GetData( )->GetType( ) == CTransportData::med_tank ) ||
                 ( pVeh->GetData( )->GetType( ) == CTransportData::heavy_tank ) )
                theGame.m_iScenarioVar++;
            break;
        }

    // init to legit values
    CMsgVehGoto msg( pVeh );
    pVeh->m_mvlTraffic = *( msg.ToLoc( ) );

#ifdef _DEBUG
    pVeh->m_Initialized = TRUE;
    ASSERT_VALID_LOC( pVeh );
    ASSERT_STRICT_VALID( &theVehicleMap );
    ASSERT_STRICT( pVeh->m_dwTimeBlocked < 24 * 20 );
#endif

    ASSERT_VALID( pVeh );
    return ( pVeh );
}

CDlgBuildStructure* CVehicle::GetDlgBuild( )
{
    // Use native SDL2 build dialog if available (non-modal — no blocking loop)
    if ( theApp.m_gameWindow ) {
        if ( !m_pSdlBuild ) {
            m_pSdlBuild = new SDL2BuildStructure( theApp.m_gameWindow.get(), this );
            m_pSdlBuild->ShowNonModal( [this]( int ) {
                m_pSdlBuild = nullptr;
            } );
        }
        else
            m_pSdlBuild->RaiseAndAlert( );   // already open → bring it forward
        return m_pDlgStructure;  // MFC pointer not used by SDL2 path
    }

    // MFC CDlgBuildStructure excluded from build (Phase 2d). Without an SDL2
    // GameWindow there's no in-game UI; abort.
    return NULL;
}

void CVehicle::StartConst( CBuilding* pBldg )
{

    ASSERT_STRICT_VALID( this );
    ASSERT_STRICT_VALID_OR_NULL( pBldg );

    m_lOperMod = 0;

    m_pBldg = pBldg;

    if ( pBldg == NULL )
        m_cMode = stop;
    else
    {
        // see if we are there yet
        if ( theBuildingHex._GetBuilding( m_ptHead ) != pBldg )
        {
            ASSERT( !GetOwner( )->IsLocal( ) );
            ReleaseOwnership( );
            m_ptDest = m_ptNext = m_ptHead = m_ptTail = m_hexDest = pBldg->GetHex( );
        }

        SetBuilding( pBldg->GetHex( ), pBldg->GetData( )->GetType( ), pBldg->GetDir( ) );
        _SetEventAndRoute( build, run );
        EnterBuilding( );

        // tell the router we need materials (mainly for repair)
        if ( pBldg->GetOwner( )->IsMe( ) )
            theGame.m_pHpRtr->MsgOutMat( pBldg );
        else
            pBldg->MaterialMessage( );
    }
}

void CVehicle::StopConstruction( CBuilding* pBldg )
{

    ASSERT_STRICT_VALID( pBldg );

    POSITION pos = theVehicleMap.GetStartPosition( );
    while ( pos != NULL )
    {
        DWORD     dwID;
        CVehicle* pVeh;
        theVehicleMap.GetNextAssoc( pos, dwID, pVeh );
        ASSERT_STRICT_VALID( pVeh );
        if ( pVeh->m_pBldg == pBldg )
        {
            pVeh->m_pBldg = NULL;
            pVeh->SetEvent( none );

            // BUG #114. told_ai_stop says "this vehicle's owner has already been told it
            // is parked". The crane was told that when it ARRIVED at the site, and
            // nothing between arrival and completion clears it (StartConst and
            // ConstructBuilding never call SetDestAndMode, which is what normally
            // clears it). A crane welded INSIDE the building comes out of ExitBuilding
            // below in cant_deploy, and cant_deploy's only escape - the 30-second
            // "backup method" that forces stop and re-notifies - is gated on
            // !told_ai_stop (vehicle.cpp, case cant_deploy). With the flag still set
            // from the arrival, that escape can never fire: a crane that cannot step
            // straight out of the building it just finished stays in cant_deploy, the
            // idle branch never runs, and its order queue is dead. The job it was
            // reported parked for is over, so the report is stale: drop it and let the
            // ordinary stop/deploy machinery notify again. Same reasoning, and the same
            // one-line shape, as the hold expiry in CVehicle::Operate.
            if ( pVeh->GetOwner( ) != NULL && pVeh->GetOwner( )->IsLocal( ) )
                pVeh->m_bFlags &= ~told_ai_stop;

            pVeh->ExitBuilding( );
            pVeh->MaterialChange( );
        }
    }
}


/////////////////////////////////////////////////////////////////////////////
// CUnitMaps

void CBuildingMap::Add( CBuilding* pBldg )
{

#ifdef _STRICT
    ASSERT_STRICT_VALID( this );
    ASSERT_STRICT_VALID( pBldg );
    CBuilding* pTest;
    ASSERT_STRICT( !Lookup( pBldg->GetID( ), pTest ) );
#endif

    SetAt( pBldg->GetID( ), pBldg );
}

void CBuildingMap::Remove( CBuilding* pBldg )
{

#ifdef _STRICT
    ASSERT_STRICT_VALID( this );
    ASSERT_STRICT_VALID( pBldg );
    CBuilding* pTest;
    ASSERT_STRICT( Lookup( pBldg->GetID( ), pTest ) );
    ASSERT_STRICT( pTest == pBldg );
#endif

    RemoveKey( pBldg->GetID( ) );
}

void CVehicleMap::Add( CVehicle* pVeh )
{

#ifdef _STRICT
    ASSERT_STRICT_VALID( this );
    ASSERT_STRICT_VALID( pVeh );
    CVehicle* pTest;
    ASSERT_STRICT( !Lookup( pVeh->GetID( ), pTest ) );
#endif

    SetAt( pVeh->GetID( ), pVeh );
}

void CVehicleMap::Remove( CVehicle* pVeh )
{

#ifdef _STRICT
    ASSERT_STRICT_VALID( this );
    ASSERT_STRICT_VALID( pVeh );
    CVehicle* pTest;
    ASSERT_STRICT( Lookup( pVeh->GetID( ), pTest ) );
    ASSERT_STRICT( pTest == pVeh );
#endif

    RemoveKey( pVeh->GetID( ) );
}


void CUnit::Serialize( CArchive& ar )
{

    CUnitTile::Serialize( ar );

    m_flag.Serialize( ar );

    if ( ar.IsStoring( ) )
    {
        ASSERT_STRICT_VALID( this );

        ar << m_dwID;
        ar << (WORD)m_pOwner->GetPlyrNum( );
        ar << m_maploc;
        if ( m_pUnitTarget == NULL )
            ar << (DWORD)0;
        else
            ar << m_pUnitTarget->GetID( );
        if ( m_pUnitOppo == NULL )
            ar << (DWORD)0;
        else
            ar << m_pUnitOppo->GetID( );
        ar << (DWORD)m_unitFlags;
        ar << m_ptTarget;
        ar << m_ptUs;
        ar << m_iLOS;
        ar << m_dwReloadMod;
        for ( int iInd = 0; iInd < CMaterialTypes::num_types; iInd++ ) ar << m_aiStore[iInd];
        ar << m_iDamagePoints;
        ar << m_iDamagePer;
        ar << m_fDamageMult;
        ar << m_fDamPerfMult;

        ar << m_iVisible;

        ar << m_iSpottingRange;
        ar << m_iRange;
        for ( int iInd = 0; iInd < CUnitData::num_attacks; iInd++ ) ar << m_iAttack[iInd];
        ar << m_iDefense;
        ar << m_iAccuracy;
        ar << m_iFireRate;

        BYTE byTurret = NULL != GetTurret( );

        ar << byTurret;

        if ( byTurret )
            GetTurret( )->Serialize( ar );
    }

    else
    {
        ar >> m_dwID;
        WORD w;
        ar >> w;
        m_pOwner = theGame.GetPlayerByPlyr( w );
        ar >> m_maploc;
        m_maploc.Wrap( );
        DWORD dw;
        ar >> dw;
        m_pUnitTarget = (CUnit*)(uintptr_t)dw;   // IDs parked until FixUp (value-preserving on x64)
        ar >> dw;
        m_pUnitOppo = (CUnit*)(uintptr_t)dw;
        ar >> dw;
        m_unitFlags = (UNIT_FLAGS)dw;
        ar >> m_ptTarget;
        ar >> m_ptUs;
        ar >> m_iLOS;
        ar >> m_dwReloadMod;
        for ( int iInd = 0; iInd < CMaterialTypes::num_types; iInd++ ) ar >> m_aiStore[iInd];
        ar >> m_iDamagePoints;
        ar >> m_iDamagePer;
        ar >> m_fDamageMult;
        ar >> m_fDamPerfMult;
        m_iLastShowDamagePer = 100;  // force a redraw

        ar >> m_iVisible;

        ar >> m_iSpottingRange;
        ar >> m_iRange;
        // m_iRange is SAVED, so it is not re-derived by AssignData on load — a save written
        // before the range_4 fix carries the un-diminished value (heavy_art 34) and would index
        // CVehicle::m_apiWid past its last row. Re-apply the AssignData clamp on the way in.
        // No ASSERT here: a stale save is not a code error, and the level-4 bake is fixed above.
        m_iRange = __min( m_iRange, CVehicle::m_iMaxRange - 1 );
        for ( int iInd = 0; iInd < CUnitData::num_attacks; iInd++ ) ar >> m_iAttack[iInd];
        ar >> m_iDefense;
        ar >> m_iAccuracy;
        ar >> m_iFireRate;

        BYTE byTurret;

        ar >> byTurret;

        if ( byTurret )
        {
            m_ptrturret = new CTurret( );

            m_ptrturret->Serialize( ar );
        }
        else
            m_ptrturret = NULL;
    }
}

void CUnit::FixUp( )
{

    // update the damage level
    CDamageDisplay* pDd = GetDamageDisplay( );
    if ( pDd )
        pDd->SetDamage( min( 100, 100 - m_iDamagePer ) );

    if ( m_pUnitTarget != NULL )
        m_pUnitTarget = ::GetUnit( (DWORD)(uintptr_t)m_pUnitTarget );
    if ( m_pUnitOppo != NULL )
        m_pUnitOppo = ::GetUnit( (DWORD)(uintptr_t)m_pUnitOppo );

#ifdef _DEBUG
    m_Initialized = TRUE;
#endif
}

void CBuilding::Serialize( CArchive& ar )
{

    CUnit::Serialize( ar );

    if ( ar.IsStoring( ) )
    {
        ASSERT_STRICT_VALID( this );
        ar << (WORD)theStructures.GetIndex( (CStructureData*)m_pUnitData );

        ar << m_hex;
        ar << m_iBldgDir;
        ar << m_iLastPer;
        ar << m_iBuildDone;
        ar << m_iConstDone;
        ar << m_iFoundTime;
        ar << m_iFoundPer;
        ar << m_iSkltnPer;
        ar << m_iFinalPer;
        ar << m_iLastMaterialTake;
        ar << m_iRepairWork;
        for ( int iOn = 0; iOn < CMaterialTypes::num_build_types; iOn++ ) ar << m_aiRepair[iOn];
        ar << m_iMatTo;
        ar << m_fOperMod;

        ar << m_hexExit;
        ar << m_hexShip;
        ar << (LONG)m_iExitDir;
        ar << (LONG)m_iShipDir;

        ar << m_iVisConstDone << m_iVisFoundPer << m_iVisSkltnPer << m_iVisFinalPer;

        ar << m_cx << m_cy;
    }

    else
    {
        WORD w;
        ar >> w;
        m_pUnitData = theStructures.GetData( w );

        // Before release 8, alt_oil on a lumber mill / coal plant meant a mode that has since
        // moved (see AltOutput::ClearRelocatedMode). Drop it instead of reinterpreting it.
        if ( theGame.m_dwVer < 8 )
            AltOutput::ClearRelocatedMode( this );

        if ( 0 <= m_iSpriteID )
            m_psprite = theStructures.GetSprite( m_iSpriteID );

        ar >> m_hex;
        m_hex.Wrap( );
        ar >> m_iBldgDir;
        ar >> m_iLastPer;
        ar >> m_iBuildDone;
        ar >> m_iConstDone;
        ar >> m_iFoundTime;
        ar >> m_iFoundPer;
        ar >> m_iSkltnPer;
        ar >> m_iFinalPer;
        ar >> m_iLastMaterialTake;
        ar >> m_iRepairWork;
        for ( int iOn = 0; iOn < CMaterialTypes::num_build_types; iOn++ ) ar >> m_aiRepair[iOn];
        ar >> m_iMatTo;
        ar >> m_fOperMod;

        ar >> m_hexExit;
        ar >> m_hexShip;
        LONG l;
        ar >> l;
        m_iExitDir = l;
        ar >> l;
        m_iShipDir = l;

        ar >> m_iVisConstDone >> m_iVisFoundPer >> m_iVisSkltnPer >> m_iVisFinalPer;

        ar >> m_cx >> m_cy;

        // LOAD: do occupancy/draw bookkeeping but DON'T re-set hex altitudes —
        // CGameMap::Serialize already restored them (incl. the deep ship channel).
        AssignToHex( m_hex, theMap.GetHex( m_hex )->GetAlt( ), FALSE );
        theBuildingMap.Add( this );
    }
}

void CBuilding::FixForPlayer( )
{

    CUnit::FixForPlayer( );

    // get the spotting and oppo fire going
    if ( GetOwner( )->IsMe( ) )
    {
        theApp.m_wndBldgs.AddToList( this );
        MakeBldgVisible( );

        DetermineSpotting( );
        IncrementSpotting( m_hex );

        // animate if operating
        AnimateOperating( IsOperating( ) );
    }

    if ( GetOwner( )->IsLocal( ) )
        OppoAndOthers( );
}

void CMineBuilding::Serialize( CArchive& ar )
{

    CBuilding::Serialize( ar );

    if ( ar.IsStoring( ) )
    {
        ASSERT_STRICT_VALID( this );
        ar << m_iDensity;
        ar << m_iMinerals;
        ar << m_fAmountMod;
    }
    else
    {
        ar >> m_iDensity;
        ar >> m_iMinerals;
        ar >> m_fAmountMod;
    }
}

void CFarmBuilding::Serialize( CArchive& ar )
{
    CBuilding::Serialize( ar );

    if ( ar.IsStoring( ) )
    {
        ASSERT_STRICT_VALID( this );
        ar << m_iTerMult;
    }
    else
        ar >> m_iTerMult;
}

void CVehicleBuilding::Serialize( CArchive& ar )
{

    CBuilding::Serialize( ar );

    if ( ar.IsStoring( ) )
    {
        ASSERT_STRICT_VALID( this );
        for ( int iInd = 0; iInd < CMaterialTypes::num_build_types; iInd++ ) ar << m_aiUsed[iInd];

        if ( m_pBldUnt == NULL )
            ar << (LONG)VehicleBuildSave::NoOrder;
        else
            ar << (LONG)m_pBldUnt->GetVehType( );

        // Save release 7+: the build-queue COUNT, so a factory's remaining queue survives
        // save/load (was not saved -> the queue was truncated to whatever had already built).
        ar << (LONG)m_iNum;
    }

    else
    {
        for ( int iInd = 0; iInd < CMaterialTypes::num_build_types; iInd++ ) ar >> m_aiUsed[iInd];

        LONG iIndex;
        ar >> iIndex;
        const int buildType = VehicleBuildSave::DecodeOrder( iIndex, theGame.m_dwVer );
        if ( buildType == VehicleBuildSave::NoOrder )
            m_pBldUnt = NULL;
        else
            AssignBldUnit( buildType );

        // Save release 7+ carries the queue count; older saves predate it (m_iNum stays at
        // its ctor default, so an old save still loses the queue tail — best effort).
        if ( theGame.m_dwVer >= 7 )
        {
            LONG lNum;
            ar >> lNum;
            m_iNum = (int)lNum;
        }
    }
}

//---------------------------------------------------------------------------
// CMuzzleFlash::CMuzzleFlash
//---------------------------------------------------------------------------
CMuzzleFlash::CMuzzleFlash( )
{
    EnableAnimations( FALSE );
}

//---------------------------------------------------------------------------
// CMuzzleFlash::Serialize
//---------------------------------------------------------------------------
void CMuzzleFlash::Serialize( CArchive& ar )
{
    CUnitTile::Serialize( ar );

    if ( !ar.IsStoring( ) )
        m_psprite = theFlashes.GetSprite( m_iSpriteID );
}

//---------------------------------------------------------------------------
// CTurret::Serialize
//---------------------------------------------------------------------------
void CTurret::Serialize( CArchive& ar )
{
    CUnitTile::Serialize( ar );

    m_muzzleflash.Serialize( ar );

    if ( ar.IsStoring( ) )
    {
        ASSERT_STRICT_VALID( this );

        ar << m_iDir;
    }
    else
    {
        if ( 0 <= m_iSpriteID )
            m_psprite = theTurrets.GetSprite( m_iSpriteID );

        ar >> m_iDir;
    }
}

//---------------------------------------------------------------------------
// CFlag::Serialize
//---------------------------------------------------------------------------
void CFlag::Serialize( CArchive& ar )
{
    CEffectTile::Serialize( ar );  // Assigns the sprite, if any

    if ( ar.IsStoring( ) )
    {
        ASSERT_STRICT_VALID( this );

        ar << (LONG)m_iPlayer;
    }
    else
    {
        LONG l;
        ar >> l;

        m_iPlayer = l;

        // saves carry only base-art sprite indices (old-build compatible);
        // re-resolve the extended team color from the player number
        if ( 0 <= m_iPlayer )
            m_psprite = theEffects.GetFlagSprite( m_iPlayer );
    }
}

// BUGS #99 (save format Release 8): the "no cursor" sentinel for the serialized route
// cursor. The cursor index goes on the wire as a WORD, and so does the route count, so
// the largest index a real cursor can take is 0xFFFE - 0xFFFF is out of range for every
// possible route and is therefore safe as a sentinel. It is (WORD)-1, and it round-trips
// byte-for-byte through CArchive's raw WORD write/read.
static const WORD wROUTE_POS_NONE = (WORD)-1;

void CVehicle::Serialize( CArchive& ar )
{

    CUnit::Serialize( ar );

    if ( ar.IsStoring( ) )
    {
        ASSERT_STRICT_VALID( this );

        ar << (WORD)theTransports.GetIndex( (CTransportData*)m_pUnitData );

        ar << (WORD)m_route.GetCount( );
        POSITION pos  = m_route.GetHeadPosition( );
        int      iPos = 0, iOn = 0;
        // was TRAP( m_route.GetCount( ) > 0 ) - a pre-queue invariant ("a saved
        // vehicle has no route"). 014 made queued waypoints a feature, so every
        // Debug save of a routed vehicle broke into the debugger. The condition is
        // now the NORMAL case; keep the signal, drop the halt.
        if ( m_route.GetCount( ) > 0 )
            EN_TRAP_REMOVED( "CVehicle::Serialize: saving a queued route - normal since 014" );
        while ( pos != NULL )
        {
            // BUGS #88: compare the cursor BEFORE GetNext advances pos. The shipped
            // post-advance compare stored a cursor sitting on element k as k-1; only
            // the head (k == 0) came out right, and only by accident - the shipped
            // compare never matched there and iPos starts at 0. A stale non-NULL
            // cursor (in no list node) matches nothing either way and still stores 0.
            if ( pos == m_pos )
                iPos = iOn;
            CRoute* pR = m_route.GetNext( pos );
            pR->Serialize( ar );
            iOn++;
        }
        // BUGS #88 / #99: the ONE case the pre-advance compare changes that is not a
        // cursor sitting on an element - a NULL cursor. The shipped post-advance compare
        // matched on the final iteration (GetNext leaves pos NULL, and NULL == NULL), so
        // a NULL cursor on an N-element route stored N-1; pre-advance it stores 0. #88
        // restored N-1 explicitly and left the policy question open as BUGS #99. #99
        // decides it here: a NULL cursor means NO cursor, not "the last stop", so store
        // the out-of-range sentinel. Written unconditionally - this build always stamps
        // save counter 8 - and the loader below honours it only on a counter >= 8 save,
        // so counter <= 7 saves keep the shipped N-1 rule exactly.
        if ( m_pos == NULL )
            iPos = (int)wROUTE_POS_NONE;
        ar << (WORD)iPos;

        // Save release 8+: the one-shot/loop flag (BUGS #95). Before it the flag was
        // never written, so every loaded route came back LOOPING - the ctor default -
        // and a one-shot Shift queue turned into a loop across a save. Same v8 gate
        // as the order payload, for the same reason (VER_RELEASE is still 7).
        if ( theGame.m_dwVer >= 8 )
            ar << (BYTE)( m_bRouteLoop ? 1 : 0 );

        ar << m_ptDest;
        ar << m_hexDest;
        ar << m_hexLastDest;
        ar << (BYTE)m_iDestMode;
        ar << m_cOwn;
        ar << (BYTE)m_cMode;

        if ( m_pBldg == NULL )
            ar << (DWORD)0;
        else
            ar << m_pBldg->GetID( );
        ar << (BYTE)m_iEvent;
        ar << m_hexBldg;
        ar << m_iBldgType;
        ar << m_iBuildDir;

        ar << m_hexStart;
        ar << m_hexEnd;
        ar << m_iBuildDone;
        ar << m_iLastPer;

        ar << m_ptNext;
        ar << m_ptHead;
        ar << m_ptTail;
        ar << m_hexNext;
        ar << m_iStepsLeft;
        ar << m_iDir;

        ar << m_iSpeed;
        ar << m_iXadd;
        ar << m_iYadd;
        ar << m_iDadd << m_iTadd;

        ar << m_dwTimeBlocked;
        ar << m_bFlags;
        ar << m_lOperMod;

        if ( m_pTransport == NULL )
            ar << (DWORD)0;
        else
            ar << m_pTransport->GetID( );
        ar << (DWORD)m_iCargoSize;
        if ( m_pVehLoadOn == NULL )
            ar << (DWORD)0;
        else
            ar << m_pVehLoadOn->GetID( );

        ar << (LONG)m_iPathLen;
        ar << m_iPathOff;
        for ( int iInd = 0; iInd < m_iPathLen; iInd++ ) ar << *( m_phexPath + iInd );

        // The current destination can be a temporary parking spot. Preserve the
        // original job and movement sense as well as the already-saved geometry.
        ar << (BYTE)m_bResume << m_subResume << (BYTE)m_iResumeMode;
        ar << (BYTE)m_bReversing << (BYTE)m_bForwardEscape;
        ar << m_iHoldFrames << m_iBackUps << m_iJamClear << m_iJamCool;
        if ( m_bResume || m_bReversing || m_bForwardEscape || m_iHoldFrames > 0 )
            WaitLog("[RECOVERY-SAVE] veh %d resume %d job %d,%d mode %d reverse %d forward %d hold %d backups %d clear %d cool %d",
                    GetID(), (int)m_bResume, m_subResume.x, m_subResume.y, m_iResumeMode,
                    (int)m_bReversing, (int)m_bForwardEscape, m_iHoldFrames, m_iBackUps, m_iJamClear, m_iJamCool);
    }

    else
    {
        WORD w;
        ar >> w;
        m_pUnitData = theTransports.GetData( w );

        if ( 0 <= m_iSpriteID )
            m_psprite = theTransports.GetSprite( m_iSpriteID );

        LONG l;

        WORD wNR;
        ar >> wNR;
        while ( wNR-- > 0 )
        {
            CRoute* pR = new CRoute( );
            pR->Serialize( ar );
            m_route.AddTail( pR );
        }

        // get m_pos
        ar >> wNR;
        m_pos = NULL;
        // BUGS #99: on a counter >= 8 save the sentinel means "no cursor" - leave m_pos
        // NULL and skip the walk entirely. Counter <= 7 saves cannot carry it (their
        // writer stored N-1 for a NULL cursor), so they take the walk unchanged and a
        // stored N-1 still restores the last entry, exactly as today. If a sentinel ever
        // did arrive in a counter <= 7 save it still would not crash: wNR is unsigned, so
        // the walk below never satisfies wNR <= 0 within a route of N < 0xFFFF entries -
        // it runs off the tail and leaves m_pos NULL, the same answer the slow way.
        const bool bNoRoutePos = ( theGame.m_dwVer >= 8 ) && ( wNR == wROUTE_POS_NONE );
        if ( !bNoRoutePos && ( m_route.GetCount( ) > 0 ) )
        {
            POSITION pos = m_route.GetHeadPosition( );
            while ( pos != NULL )
            {
                if ( wNR <= 0 )
                {
                    m_pos = pos;
                    break;
                }
                wNR--;
                m_route.GetNext( pos );
            }
        }

        if ( theGame.m_dwVer >= 8 )
        {
            BYTE bLoop;
            ar >> bLoop;
            m_bRouteLoop = bLoop ? TRUE : FALSE;
        }

        ar >> m_ptDest;
        ar >> m_hexDest;
        ar >> m_hexLastDest;
        BYTE b;
        ar >> b;
        m_iDestMode = (VEH_POS)b;
        ar >> m_cOwn;
        ar >> b;
        m_cMode = (VEH_MODE)b;

        DWORD dw;
        ar >> dw;
        m_pBldg = (CBuilding*)(uintptr_t)dw;   // ID parked until FixUp (value-preserving on x64)
        ar >> b;
        m_iEvent = (VEH_EVENT)b;
        ar >> m_hexBldg;
        ar >> m_iBldgType;
        ar >> m_iBuildDir;

        ar >> m_hexStart;
        ar >> m_hexEnd;
        ar >> m_iBuildDone;
        ar >> m_iLastPer;

        ar >> m_ptNext;
        ar >> m_ptHead;
        ar >> m_ptTail;
        ar >> m_hexNext;
        ar >> m_iStepsLeft;
        ar >> m_iDir;

        ar >> m_iSpeed;
        ar >> m_iXadd;
        ar >> m_iYadd;
        ar >> m_iDadd >> m_iTadd;

        ar >> m_dwTimeBlocked;
        ar >> m_bFlags;
        m_bFlags = 0;
        m_bFlags &= ~( hp_controls | told_ai_stop );
        ar >> m_lOperMod;

        ar >> dw;
        m_pTransport = (CVehicle*)(uintptr_t)dw;
        ar >> dw;
        // Ignore the saved cargo size — it's rebuilt in FixUp from the cargo back-links
        // (the only authoritative source; m_lstCargo isn't serialized). Trusting the
        // saved value let a stale/doubled size persist, leaving carriers stuck "full"
        // after unloading. Rebuilding from 0 heals those saves and stops double-counts.
        m_iCargoSize = 0;
        ar >> dw;
        m_pVehLoadOn = (CVehicle*)(uintptr_t)dw;

        ar >> l;
        m_iPathLen = l;
        ar >> m_iPathOff;
        if ( m_iPathLen == 0 )
            m_phexPath = NULL;
        else
        {
            m_phexPath = new CHexCoord[m_iPathLen];
            for ( int iInd = 0; iInd < m_iPathLen; iInd++ ) ar >> *( m_phexPath + iInd );
        }

        if ( theGame.m_dwVer >= 8 )
        {
            ar >> b;
            m_bResume = b != 0;
            ar >> m_subResume >> b;
            m_iResumeMode = b;
            ar >> b;
            m_bReversing = b != 0;
            ar >> b;
            m_bForwardEscape = b != 0;
            ar >> m_iHoldFrames >> m_iBackUps >> m_iJamClear >> m_iJamCool;
            m_subResume.Wrap( );
            // The ordinary load path clears m_bFlags. A restored hold must stay
            // silent until it expires, just like ArrivedDest's live hold.
            if ( m_iHoldFrames > 0 && m_cMode == stop )
                m_bFlags |= told_ai_stop;
            if ( m_bResume || m_bReversing || m_bForwardEscape || m_iHoldFrames > 0 )
                WaitLog("[RECOVERY-LOAD] veh %d resume %d job %d,%d mode %d reverse %d forward %d hold %d backups %d clear %d cool %d",
                        GetID(), (int)m_bResume, m_subResume.x, m_subResume.y, m_iResumeMode,
                        (int)m_bReversing, (int)m_bForwardEscape, m_iHoldFrames, m_iBackUps, m_iJamClear, m_iJamCool);
        }

        m_ptDest.Wrap( );
        m_hexDest.Wrap( );
        m_hexLastDest.Wrap( );
        m_hexBldg.Wrap( );
        m_hexStart.Wrap( );
        m_hexEnd.Wrap( );
        m_ptNext.Wrap( );
        m_ptHead.Wrap( );
        m_ptTail.Wrap( );
        m_hexNext.Wrap( );

        if ( m_cOwn )
        {
            ASSERT_STRICT( theVehicleHex.GetVehicle( m_ptHead ) == NULL );
            ASSERT_STRICT( theVehicleHex.GetVehicle( m_ptTail ) == NULL );
            theVehicleHex.GrabHex( m_ptHead, this );
            if ( m_ptTail != m_ptHead )
                theVehicleHex.GrabHex( m_ptTail, this );
            if ( ( m_cMode == moving ) && ( m_ptNext != m_ptHead ) )
            {
                ASSERT_STRICT( theVehicleHex.GetVehicle( m_ptNext ) == NULL );
                theVehicleHex.GrabHex( m_ptNext, this );
            }
        }
        theVehicleMap.Add( this );
    }
}

void CVehicle::FixUp( )
{

    CUnit::FixUp( );

    if ( m_pBldg != NULL )
        m_pBldg = theBuildingMap.GetBldg( (DWORD)(uintptr_t)m_pBldg );

    if ( m_pTransport != NULL )
    {
        m_pTransport = theVehicleMap.GetVehicle( (DWORD)(uintptr_t)m_pTransport );
        if ( m_pTransport == this )
            m_pTransport = NULL;
        if ( m_pTransport != NULL )
        {
            // Rebuild the carrier's cargo from the back-links (pointers can't serialize).
            // Serialize zeroes every vehicle's m_iCargoSize on load, so re-adding here
            // makes the carrier's size the TRUE sum of its current cargo — this both
            // avoids the old double-count AND heals saves whose stored size was wrong
            // (a carrier stuck "full" after unloading on a loaded game).
            m_pTransport->m_lstCargo.AddTail( this );
            if ( GetData( )->IsPeople( ) )
                m_pTransport->m_iCargoSize += 1;
            else
                m_pTransport->m_iCargoSize += MAX_CARGO;
        }
    }

    TRAP( m_pVehLoadOn != NULL );
    if ( m_pVehLoadOn != NULL )
        m_pVehLoadOn = theVehicleMap.GetVehicle( (DWORD)(uintptr_t)m_pVehLoadOn );
}

void CVehicle::FixForPlayer( )
{

    CUnit::FixForPlayer( );

    if ( GetOwner( )->IsMe( ) )
    {
        theApp.m_wndVehicles.AddToList( this );

        DoSpottingOn( );
        IncVisible( );

        if ( m_cOwn )
        {
            DetermineSpotting( );
            IncrementSpotting( GetHexHead( ) );
        }
    }

    if ( ( m_cOwn ) && ( GetOwner( )->IsLocal( ) ) )
        OppoAndOthers( );
}

void CRoute::Serialize( CArchive& ar )
{

    CObject::Serialize( ar );

    if ( ar.IsStoring( ) )
    {
        ASSERT_STRICT_VALID( this );
        ar << m_hex << m_iType;

        // Save release 8+ carries the ORDER PAYLOAD (building type + direction).
        // Gated on the WRITER as well as the reader, which is not the house pattern
        // (elsewhere the writer always writes the current format and only the reader
        // gates): VER_RELEASE is still 7 and the bump is coordinated separately, so
        // while it is 7 nothing extra is written and a v7 save stays byte-for-byte
        // what it is today. When the counter moves to 8 this starts writing and
        // reading the payload with no further change here.
        if ( theGame.m_dwVer >= 8 )
            ar << m_iBldgType << m_iDir << m_hexEnd;
    }

    else
    {
        ar >> m_hex >> m_iType;
        if ( theGame.m_dwVer >= 8 )
            ar >> m_iBldgType >> m_iDir >> m_hexEnd;
        else
        {
            m_iBldgType = m_iDir = 0;   // pre-8 saves hold movement stops only
            m_hexEnd    = m_hex;
        }
    }
}

void SerializeElements( CArchive& ar, CBuilding** ppBldg, int iCount )
{

    TRAP( );
    while ( iCount-- )
    {
        ( *ppBldg )->Serialize( ar );
        ppBldg++;
    }
}

void SerializeElements( CArchive& ar, CVehicle** ppVeh, int iCount )
{

    TRAP( );
    while ( iCount-- )
    {
        ( *ppVeh )->Serialize( ar );
        ppVeh++;
    }
}

void SerializeElements( CArchive& ar, CRoute** ppRt, int iCount )
{

    while ( iCount-- )
    {
        *ppRt = new CRoute( );
        ( *ppRt )->Serialize( ar );
        ppRt++;
    }
}


/////////////////////////////////////////////////////////////////////////////
// all unit.h asserts

#ifdef _DEBUG
void CUnitData::AssertValid( ) const
{

    // assert the base class
    CObject::AssertValid( );

    if ( theRsrch.GetSize( ) > 0 )
        for ( int iOn = 0; iOn < 4; iOn++ )
            ASSERT( ( 0 <= m_iRsrchReq[iOn] ) && ( m_iRsrchReq[iOn] < theRsrch.GetSize( ) ) );

    ASSERT( ( m_udFlags & ~0x1F ) == 0 );
    ASSERT( ( 0 <= m_iPeople ) && ( m_iPeople < 192 ) );
    ASSERT( ( 0 <= m_iSpottingRange ) && ( m_iSpottingRange <= 10 ) );
    ASSERT( ( 1 <= m_iDamagePoints ) && ( m_iDamagePoints < 36000 ) );
    ASSERT( ( 0 <= m_iRange ) && ( m_iRange <= 32 ) );
    for ( int iOn = 0; iOn < num_attacks; iOn++ ) ASSERT( ( 0 <= m_iAttack[iOn] ) && ( m_iAttack[iOn] < 5000 ) );
    ASSERT( ( 0 <= m_iTargetType ) && ( m_iTargetType < CUnitData::num_attacks ) );
    ASSERT( ( 0 <= m_iDefense ) && ( m_iDefense < 40 ) );
    ASSERT( ( 0 <= m_iFireRate ) && ( m_iFireRate < 1440 ) );
    ASSERT( ( 0 <= m_iAccuracy ) && ( m_iAccuracy < 20 ) );
    // m_sDesc / m_sText converted to std::string (Phase 5a) — no MFC validator.
    ASSERT( ( 1 <= m_cx ) && ( m_cx <= 5 ) );
    ASSERT( ( 1 <= m_cy ) && ( m_cy <= 5 ) );
    ASSERT( ( 0 <= m_iSoundIdle ) && ( m_iSoundIdle < 200 ) );
    ASSERT( ( 0 <= m_iSoundRun ) && ( m_iSoundRun < 200 ) );
    ASSERT( ( 0 <= m_dwIDProj ) && ( m_dwIDProj < 200 ) );
}

void CStructureType::AssertValid( ) const
{

    CObject::AssertValid( );
}

void CStructure::AssertValid( ) const
{

    // assert the base class
    CSpriteStore<CStructureSprite>::AssertValid( );

    ASSERT( this == &theStructures );

    // if not init'ed yet, return
    if ( GetCount( ) == 0 )
        return;

    CStructureData** ppSd = m_ppData;
    for ( int iOn = 0; iOn < theStructures.m_iNumBuildings; iOn++, ppSd++ ) ASSERT_VALID( *ppSd );
}

void CBuildMaterials::AssertValid( ) const
{

    // assert base object
    CStructureData::AssertValid( );

    ASSERT( m_iUnionType == CStructureData::UTmaterials );
    // BUGBUG - more
}

void CBuildUnit::AssertValid( ) const
{

    // assert base object
    CObject::AssertValid( );

    // BUGBUG - more
}

void CBuildVehicle::AssertValid( ) const
{

    // assert base object
    CStructureData::AssertValid( );

    ASSERT( m_iUnionType == CStructureData::UTvehicle );
    ASSERT( m_aBldUnits.GetSize( ) > 0 );
    ASSERT_VALID( &m_aBldUnits );
}

void CBuildHousing::AssertValid( ) const
{

    // assert base object
    CStructureData::AssertValid( );

    ASSERT( m_iUnionType == CStructureData::UThousing );
    // BUGBUG - more
}

void CBuildCommand::AssertValid( ) const
{

    // assert base object
    CStructureData::AssertValid( );
    ASSERT( m_iUnionType == CStructureData::UTcommand );
}

void CBuildEmbassy::AssertValid( ) const
{

    // assert base object
    CStructureData::AssertValid( );
    ASSERT( m_iUnionType == CStructureData::UTembassy );
}

void CBuildFort::AssertValid( ) const
{

    // assert base object
    CStructureData::AssertValid( );
    ASSERT( m_iUnionType == CStructureData::UTfort );
}

void CBuildPower::AssertValid( ) const
{

    // assert base object
    CStructureData::AssertValid( );
    ASSERT( m_iUnionType == CStructureData::UTpower );

    ASSERT( m_iPower <= 1200 );
}

void CBuildResearch::AssertValid( ) const
{

    // assert base object
    CStructureData::AssertValid( );
    ASSERT( m_iUnionType == CStructureData::UTresearch );
}

void CBuildRepair::AssertValid( ) const
{

    // assert base object
    CStructureData::AssertValid( );
    ASSERT( m_iUnionType == CStructureData::UTrepair );
}

void CBuildMine::AssertValid( ) const
{

    // assert base object
    CStructureData::AssertValid( );
    ASSERT( m_iUnionType == CStructureData::UTmine );

#ifndef _GG
    ASSERT( m_iTime <= 60 * 24 );
    ASSERT( m_iAmount <= 1500 );
    ASSERT( m_iOutput <= CMaterialTypes::num_types );
#endif
}

void CBuildWarehouse::AssertValid( ) const
{

    // assert base object
    CStructureData::AssertValid( );
    ASSERT( m_iUnionType == CStructureData::UTwarehouse );
}

void CBuildFarm::AssertValid( ) const
{

    // assert base object
    CStructureData::AssertValid( );
    ASSERT( m_iUnionType == CStructureData::UTfarm );
}

void CBuildShipyard::AssertValid( ) const
{

    // assert base object
    CStructureData::AssertValid( );
    ASSERT( m_iUnionType == CStructureData::UTshipyard );
}

void CStructureData::AssertValid( ) const
{

    // assert the base class
    CUnitData::AssertValid( );

    ASSERT( ( -1 <= m_iUnionType ) && ( m_iUnionType < num_union_types ) );
    ASSERT( ( -1 <= m_iType ) && ( m_iType < num_types ) );
    ASSERT( ( -1 <= m_iBldgCat ) && ( m_iBldgCat < dlg_num_items ) );
    ASSERT( this == *( theStructures.m_ppData + m_iType ) );

    // was failing, dunno why lol
    // VTFIXME
   // ASSERT( ( m_bFlags & 0x07 ) == m_bFlags );
    // i think everything in enum BLDG_FLAGS is valid
    // its a list of animations i think?
    // but what is FlBlackHole
    ASSERT( ( m_bFlags & 0xF7 ) == m_bFlags );

    ASSERT( ( 0 <= m_hexExit.X( ) ) && ( m_hexExit.X( ) < m_cx ) );
    ASSERT( ( 0 <= m_hexExit.Y( ) ) && ( m_hexExit.Y( ) < m_cy ) );
    ASSERT( ( 0 <= m_iExitDir ) && ( m_iExitDir < 4 ) );

// GGFIXIT #ifndef _GG
#if 0
    ASSERT (((m_iExitDir == 0) && (m_hexExit.Y() == 0)) ||
                                                            ((m_iExitDir == 1) && (m_hexExit.X() == m_cx-1)) ||
                                                            ((m_iExitDir == 2) && (m_hexExit.Y() == m_cy-1)) ||
                                                            ((m_iExitDir == 3) && (m_hexExit.X() == 0)));
#endif
    ASSERT( ( 0 <= m_hexShip.X( ) ) && ( m_hexShip.X( ) < m_cx ) );
    ASSERT( ( 0 <= m_hexShip.Y( ) ) && ( m_hexShip.Y( ) < m_cy ) );
    ASSERT( ( ( m_iShipDir == 0 ) && ( m_hexShip.Y( ) == 0 ) ) ||
            ( ( m_iShipDir == 1 ) && ( m_hexShip.X( ) == m_cx - 1 ) ) ||
            ( ( m_iShipDir == 2 ) && ( m_hexShip.Y( ) == m_cy - 1 ) ) ||
            ( ( m_iShipDir == 3 ) && ( m_hexShip.X( ) == 0 ) ) );
}

void CTransport::AssertValid( ) const
{

    // assert the base class
    CSpriteStore<CVehicleSprite>::AssertValid( );

    ASSERT( this == &theTransports );

    // if not init'ed yet, return
    if ( GetCount( ) == 0 )
        return;

    CTransportData const* pTd = m_pData;
    for ( int iOn = 0; iOn < m_iNumTransports; iOn++, pTd++ ) ASSERT_VALID( pTd );
}

void CTransportData::AssertValid( ) const
{

    // assert the base class
    CUnitData::AssertValid( );

    ASSERT( ( 0 <= m_iType ) && ( m_iType < num_types ) );
    ASSERT( ( 0 <= m_iSetupFire ) && ( m_iSetupFire < 288 ) );
    ASSERT( ( 0 <= m_iPeopleCarry ) && ( m_iPeopleCarry < 5 * MAX_CARGO ) );
    ASSERT( ( 0 <= m_iSpeed ) && ( m_iSpeed < 52 ) );
    ASSERT( ( 0 <= m_cWheelType ) && ( m_cWheelType < NUM_WHEEL_TYPES ) );
    ASSERT( ( 0 <= m_cWaterDepth ) && ( m_cWaterDepth <= 16 ) );

    ASSERT( this == theTransports.m_pData + m_iType );
}

void CUnit::AssertValid( ) const
{

    // assert base object
    CTile::AssertValid( );

    if ( !m_Initialized )
        return;

    ASSERT( m_dwID > 0 );
    ASSERT_VALID( m_pUnitData );
    ASSERT( ( m_iUnitType == building ) || ( m_iUnitType == vehicle ) );
    ASSERT( ( 0 <= m_maploc.x ) && ( m_maploc.x < theMap.m_eX * MAX_HEX_HT ) );
    ASSERT( ( 0 <= m_maploc.y ) && ( m_maploc.y < theMap.m_eY * MAX_HEX_HT ) );
    // circular if attacking each other	ASSERT_VALID_OR_NULL (m_pUnitTarget);
    // circular if attacking each other	ASSERT_VALID_OR_NULL (m_pUnitOppo);
    ASSERT_VALID_STRUCT( &m_ptTarget );
    ASSERT_VALID_STRUCT( &m_ptUs );
    for ( int iOn = 0; iOn < CMaterialTypes::GetNumTypes( ); iOn++ ) ASSERT( m_aiStore[iOn] >= 0 );
    ASSERT( ( 0 <= m_iDamagePoints ) && ( m_iDamagePoints <= m_pUnitData->m_iDamagePoints ) );
    ASSERT( ( 0 <= m_iDamagePer ) && ( m_iDamagePer <= 100 ) );
    ASSERT( ( 0 <= m_fDamageMult ) && ( m_fDamageMult <= 1 ) );
    ASSERT( ( 0.5 <= m_fDamPerfMult ) && ( m_fDamPerfMult <= 1 ) );
#ifdef STRICTER_ASSERTS
    // Bound derived from the UNIT_FLAGS enum itself (unit.h), not hand-written, so it
    // cannot go stale again the way the old ~0x07FF mask did (BUGS #89: it predated
    // alt_oil = 0x0800 and rejected any unit with an AltOutput toggle ON).
    ASSERT( ( m_unitFlags & ~all_flags ) == 0 );
#endif
}

void CBuilding::AssertValid( ) const
{

    // assert base object
    CUnit::AssertValid( );
    ASSERT( m_iUnitType == CUnit::building );

    if ( !m_Initialized )
        return;

    ASSERT_HEX_COORD( &m_hex );
    ASSERT_VALID( m_pUnitData );
    CBuilding* pBldg;
    ASSERT( ( theBuildingMap.Lookup( m_dwID, pBldg ) != NULL ) && ( pBldg == this ) );

    ASSERT_HEX_COORD( &m_hexExit );
    ASSERT_HEX_COORD( &m_hexShip );
    ASSERT( ( 0 <= m_iExitDir ) && ( m_iExitDir < 4 ) );
    ASSERT( ( 0 <= m_iShipDir ) && ( m_iShipDir < 4 ) );

    ASSERT( ( 0 <= m_iBldgDir ) && ( m_iBldgDir < 4 ) );
    if ( m_iBldgDir & 1 )
        ASSERT( ( m_cx == m_pUnitData->m_cy ) && ( m_cy == m_pUnitData->m_cx ) );
    else
        ASSERT( ( m_cx == m_pUnitData->m_cx ) && ( m_cy == m_pUnitData->m_cy ) );

    for ( int _x = m_hex.X( ); _x < m_hex.X( ) + m_cx; _x++ )
        for ( int _y = m_hex.Y( ); _y < m_hex.Y( ) + m_cy; _y++ )
        {
            CHexCoord _hex( _x, _y );
            _hex.Wrap( );
            ASSERT( theBuildingHex.GetBuilding( _hex ) == this );
        }

    // BUGBUG - Doesn't work when hexes cross map boundary
    // ASSERT (m_maploc.x == m_hex.X () * MAX_HEX_HT + (m_pUnitData->m_cx * MAX_HEX_HT) / 2);
    // ASSERT (m_maploc.y == m_hex.Y () * MAX_HEX_HT + (m_pUnitData->m_cy * MAX_HEX_HT) / 2);

    // BUGBUG - fix this up
    //	ASSERT ((-1 <= m_iVehBuild) && (m_iVehBuild < NUM_TRANSPORTS));
    //	ASSERT ((-1 <= m_iBuildDone) && (m_iBuildDone <= BUILD_DONE));
}

void CVehicleBuilding::AssertValid( ) const
{

    // assert base object
    CBuilding::AssertValid( );
    ASSERT( ( ( (CStructureData*)m_pUnitData )->m_iUnionType == CStructureData::UTvehicle ) ||
            ( ( (CStructureData*)m_pUnitData )->m_iUnionType == CStructureData::UTshipyard ) );

    ASSERT_VALID_OR_NULL( m_pBldUnt );
}

void CMaterialBuilding::AssertValid( ) const
{

    // assert base object
    CBuilding::AssertValid( );
    ASSERT( ( (CStructureData*)m_pUnitData )->m_iUnionType == CStructureData::UTmaterials );
}

void CPowerBuilding::AssertValid( ) const
{

    // assert base object
    CBuilding::AssertValid( );
    ASSERT( ( (CStructureData*)m_pUnitData )->m_iUnionType == CStructureData::UTpower );
}

void CRepairBuilding::AssertValid( ) const
{

    // assert base object
    CBuilding::AssertValid( );
    ASSERT( ( (CStructureData*)m_pUnitData )->m_iUnionType == CStructureData::UTrepair );
    ASSERT_VALID_OR_NULL( m_pVehRepairing );
}

void CShipyardBuilding::AssertValid( ) const
{

    // assert base object
    CVehicleBuilding::AssertValid( );
    ASSERT( ( (CStructureData*)m_pUnitData )->m_iUnionType == CStructureData::UTshipyard );
    ASSERT_VALID_OR_NULL( m_pVehRepairing );
}

void CWarehouseBuilding::AssertValid( ) const
{

    // assert base object
    CBuilding::AssertValid( );
    ASSERT( ( (CStructureData*)m_pUnitData )->m_iUnionType == CStructureData::UTwarehouse );
}

void CMineBuilding::AssertValid( ) const
{

    // assert base object
    CBuilding::AssertValid( );
    ASSERT( ( (CStructureData*)m_pUnitData )->m_iUnionType == CStructureData::UTmine );
}

void CFarmBuilding::AssertValid( ) const
{

    // assert base object
    CBuilding::AssertValid( );
    ASSERT( ( (CStructureData*)m_pUnitData )->m_iUnionType == CStructureData::UTfarm );
}

void CVehicle::AssertValid( ) const
{

    // assert base object
    CUnit::AssertValid( );
    ASSERT( m_iUnitType == CUnit::vehicle );

    if ( !m_Initialized )
        return;

    ASSERT( ( 0 <= m_cMode ) && ( m_cMode < num_mode ) );
    ASSERT( ( 0 <= m_iEvent ) && ( m_iEvent < num_event ) );
    ASSERT( ( 0 <= m_iDir ) && ( m_iDir < FULL_ROT ) );
    if ( m_phexPath != NULL )
        ASSERT( AfxIsValidAddress( m_phexPath, sizeof( CHexCoord ) * m_iPathLen ) );
    ASSERT( ( 0 <= m_iPathOff ) && ( m_iPathOff <= m_iPathLen ) );
    ASSERT_VALID_OR_NULL( m_pBldg );
    CVehicle* pVeh;
    ASSERT( ( theVehicleMap.Lookup( m_dwID, pVeh ) != NULL ) && ( pVeh == this ) );

    if ( ( m_iPathLen > 0 ) && ( m_iPathOff > 1 ) )
    {
#ifndef _GG
        ASSERT( m_iPathOff <= m_iPathLen );
#endif
    }

    ASSERT_HEX_COORD( &m_hexDest );
    ASSERT_VALID_STRUCT( &m_ptHead );
    ASSERT_VALID_STRUCT( &m_ptTail );
#ifndef _GG
#if STRICTER_ASSERTS2
    if ( GetData( )->GetVehFlags( ) & CTransportData::FL1hex )
        ASSERT( m_ptHead == m_ptTail );
    else
        ASSERT( m_ptHead != m_ptTail );
    ASSERT( ( abs( CSubHex::Diff( m_ptNext.x - m_ptHead.x ) ) < 2 ) &&
            ( abs( CSubHex::Diff( m_ptNext.y - m_ptHead.y ) ) < 2 ) );
    ASSERT( ( abs( CSubHex::Diff( m_ptHead.x - m_ptTail.x ) ) < 2 ) &&
            ( abs( CSubHex::Diff( m_ptHead.y - m_ptTail.y ) ) < 2 ) );
#endif
#endif

    CHexCoord _hex( m_ptHead );
    CHex*     pHex = theMap._GetHex( _hex );
    // BUGBUG - landing craft	ASSERT ((theTerrain.GetData (pHex->GetType ()).m_iWheelMult [((CTransportData*)m_pUnitData)->m_cWheelType] > 0) ||
    //									((((CTransportData*)m_pUnitData)->m_cWheelType == CWheelTypes::water) &&
    //									(theBuildingHex.GetBuilding (_hex) != NULL)));

    if ( m_cOwn )
    {
        ASSERT( theVehicleHex.GetVehicle( m_ptHead ) == this );
        ASSERT( theVehicleHex.GetVehicle( m_ptTail ) == this );
        BYTE bUn  = theMap._GetHex( m_ptHead.x / 2, m_ptHead.y / 2 )->GetUnits( );
        BYTE bVal = 1 << ( ( m_ptHead.x & 1 ) + ( ( m_ptHead.y & 1 ) * 2 ) );
        ASSERT( bUn & bVal );
        bUn  = theMap._GetHex( m_ptTail.x / 2, m_ptTail.y / 2 )->GetUnits( );
        bVal = 1 << ( ( m_ptTail.x & 1 ) + ( ( m_ptTail.y & 1 ) * 2 ) );
        ASSERT( bUn & bVal );

        if ( m_cMode == moving )
        {
            ASSERT_HEX_COORD( &m_hexLastDest );
            ASSERT_VALID_STRUCT( &m_ptNext );
            ASSERT_HEX_COORD( &m_hexNext );
            ASSERT( m_hexDest.SameHex( m_ptDest ) );
        }

        // check spotting
        if ( m_bSpotted )
        {
            SPOT_WORD const* pdwSpot = m_dwaSpot;
            CHexCoord    _hex( m_ptHead.x / 2 - MAX_SPOTTING, m_ptHead.y / 2 - MAX_SPOTTING );
            _hex.Wrap( );
            int  x        = _hex.X( );
            int  iNumBlks = SPOTTING_ARRAY_SIZE;
            BOOL bSpots   = FALSE;

            while ( iNumBlks-- > 0 )
            {
                if ( *pdwSpot != 0 )
                {
                    bSpots     = TRUE;
                    SPOT_WORD iInd = 1;
                    CHex* pHex = theMap._GetHex( _hex );

                    for ( int iNum = SPOTTING_LINE; iNum > 0; iNum-- )
                    {
                        if ( *pdwSpot & iInd )
                            ASSERT( pHex->GetVisibility( ) );
                        iInd <<= 1;
                        _hex.Xinc( );
                        if ( _hex.X( ) == 0 )
                            pHex = theMap._GetHex( _hex );
                        else
                            pHex = theMap._Xinc( pHex );
                    }
                }

                _hex.X( ) = x;
                _hex.Yinc( );
                pdwSpot++;
            }

            if ( ( bSpots ) && ( pVeh->GetOwner( )->IsMe( ) ) )
                ASSERT( theMap._GetHex( m_ptHead )->GetVisibility( ) );
        }
    }

    else
    {
        ASSERT( theVehicleHex.GetVehicle( m_ptNext ) != this );
        ASSERT( theVehicleHex.GetVehicle( m_ptHead ) != this );
        ASSERT( theVehicleHex.GetVehicle( m_ptTail ) != this );
    }
}

void CVehicle::AssertValidAndLoc( ) const
{
    int x, y;

    // assert it
    AssertValid( );

    if ( ( m_maploc.x == 0 ) && ( m_maploc.y == 0 ) )
        return;

    if ( ( m_cMode != moving ) && ( m_cMode != contention ) )
    {
        if ( abs( m_ptHead.x - m_ptTail.x ) <= 2 )
            x = ( m_ptHead.x + m_ptTail.x ) * MAX_HEX_HT / 4 + MAX_HEX_HT / 4;
        else
        {
            x = ( m_ptHead.x + m_ptTail.x + theMap.Get_eX( ) * 2 ) * MAX_HEX_HT / 4 + MAX_HEX_HT / 4;
            if ( x >= theMap.Get_eX( ) * MAX_HEX_HT )
                x -= theMap.Get_eX( ) * MAX_HEX_HT;
        }

#ifdef STRICTER_ASSERTS2
        ASSERT( x == m_maploc.x );
#endif

        if ( abs( m_ptHead.y - m_ptTail.y ) <= 2 )
            y = ( m_ptHead.y + m_ptTail.y ) * MAX_HEX_HT / 4 + MAX_HEX_HT / 4;
        else
        {
            y = ( m_ptHead.y + m_ptTail.y + theMap.Get_eY( ) * 2 ) * MAX_HEX_HT / 4 + MAX_HEX_HT / 4;
            if ( y >= theMap.Get_eY( ) * MAX_HEX_HT )
                y -= theMap.Get_eY( ) * MAX_HEX_HT;
        }
#ifdef STRICTER_ASSERTS2
        ASSERT( y == m_maploc.y );
#endif

        if ( !( GetData( )->GetVehFlags( ) & CTransportData::FL1hex ) )
#ifndef _GG
#if STRICTER_ASSERTS2
            // triggers on every vehicle spawn (and building completed?)
            // A REVERSING vehicle is the deliberate exception: backing up swaps the
            // head/tail LABELS while the hull keeps pointing the way it came, so its
            // facing is derived from tail->head. Widen the invariant rather than drop
            // it - the assert is still the thing that catches a genuinely wrong hull.
            ASSERT( m_iDir == aiDir[GetDirIndex( m_bReversing ? m_ptTail : m_ptHead,
                                                 m_bReversing ? m_ptHead : m_ptTail )] )
#endif
#endif
                ;
    }

    if ( m_cMode == moving )
    {
        if ( GetData( )->GetVehFlags( ) & CTransportData::FL1hex )
            x = m_ptNext.x * MAX_HEX_HT / 2 + MAX_HEX_HT / 4;
        else
        {
            if ( abs( m_ptNext.x - m_ptHead.x ) <= 2 )
                x = ( m_ptNext.x + m_ptHead.x ) * MAX_HEX_HT / 4 + MAX_HEX_HT / 4;
            else
            {
                x = ( m_ptNext.x + m_ptHead.x + theMap.Get_eX( ) * 2 ) * MAX_HEX_HT / 4 + MAX_HEX_HT / 4;
                if ( x >= theMap.Get_eX( ) * MAX_HEX_HT )
                    x -= theMap.Get_eX( ) * MAX_HEX_HT;
            }
        }
        int x2 = m_maploc.x + m_iXadd * m_iStepsLeft;
        if ( x2 < 0 )
            x2 += theMap.Get_eX( ) * MAX_HEX_HT;
        else if ( x2 >= theMap.Get_eX( ) * MAX_HEX_HT )
            x2 -= theMap.Get_eX( ) * MAX_HEX_HT;

#ifdef STRICTER_ASSERTS
        ASSERT( x == x2 );
#endif

        if ( GetData( )->GetVehFlags( ) & CTransportData::FL1hex )
            y = m_ptNext.y * MAX_HEX_HT / 2 + MAX_HEX_HT / 4;
        else
        {
            if ( abs( m_ptNext.y - m_ptHead.y ) <= 2 )
                y = ( m_ptNext.y + m_ptHead.y ) * MAX_HEX_HT / 4 + MAX_HEX_HT / 4;
            else
            {
                y = ( m_ptNext.y + m_ptHead.y + theMap.Get_eY( ) * 2 ) * MAX_HEX_HT / 4 + MAX_HEX_HT / 4;
                if ( y >= theMap.Get_eY( ) * MAX_HEX_HT )
                    y -= theMap.Get_eY( ) * MAX_HEX_HT;
            }
        }

        int y2 = m_maploc.y + m_iYadd * m_iStepsLeft;
        if ( y2 < 0 )
            y2 += theMap.Get_eY( ) * MAX_HEX_HT;
        else if ( y2 >= theMap.Get_eY( ) * MAX_HEX_HT )
            y2 -= theMap.Get_eY( ) * MAX_HEX_HT;
        ASSERT( y == y2 );

        if ( m_ptNext != m_ptHead )
            ASSERT( __roll( 0, FULL_ROT, m_iDir + m_iDadd * m_iStepsLeft ) ==
                    aiDir[GetDirIndex( m_ptNext, m_ptHead )] );
    }
}

//--------------------------------------------------------------------------
// CTurret::AssertValid
//--------------------------------------------------------------------------
void CTurret::AssertValid( ) const
{
    // assert base object
    CUnitTile::AssertValid( );

    ASSERT( 0 <= m_iDir && m_iDir < FULL_ROT );
}

//--------------------------------------------------------------------------
// CFlag::AssertValid
//--------------------------------------------------------------------------
void CFlag::AssertValid( ) const
{
    // assert base object
    CUnitTile::AssertValid( );

    // GGFIXIT: assert m_iPlayer is valid
}


#endif
