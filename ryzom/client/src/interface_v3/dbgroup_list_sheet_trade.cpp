// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2012  Matt RAYKOWSKI (sfb) <matt.raykowski@gmail.com>
// Copyright (C) 2013  Laszlo KIS-ADAM (dfighter) <dfighter1985@gmail.com>
// Copyright (C) 2020  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as
// published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Affero General Public License for more details.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.



#include "stdpch.h"
#include "dbgroup_list_sheet_trade.h"
#include "interface_manager.h"
#include "inventory_manager.h"
#include "nel/misc/xml_auto_ptr.h"
#include "../sheet_manager.h"
#include "nel/gui/ctrl_button.h"
#include "nel/gui/view_text.h"
#include "nel/gui/view_bitmap.h"
#include "nel/gui/group_container.h"
#include "nel/gui/ctrl_text_button.h"
#include "bot_chat_page_trade.h"
#include "nel/gui/action_handler.h"
#include "sphrase_manager.h"
#include "game_share/time_weather_season/time_and_season.h"
#include "game_share/pvp_clan.h"
#include "game_share/teleport_types.h"
#include "../string_manager_client.h"
#include "../entity_cl.h"
#include "nel/misc/common.h"


using namespace NLMISC;
using namespace std;

// ***************************************************************************
// CSheetChildTrade
// ***************************************************************************

NLMISC_REGISTER_OBJECT(CViewBase, CDBGroupListSheetTrade, std::string, "list_sheet_trade");

// ***************************************************************************
void CDBGroupListSheetTrade::CSheetChildTrade::init(CDBGroupListSheetText *pFather, uint index)
{
	// init my parent
	CSheetChild::init(pFather, index);

	CDBGroupListSheetTrade *zeFather = safe_cast<CDBGroupListSheetTrade*>(pFather);
	CInterfaceManager *pIM = CInterfaceManager::getInstance();

	// **** Bind the quality
	{
		// Basic quality
		string	db= Ctrl->getSheet()+":QUALITY";
		if( NLGUI::CDBManager::getInstance()->getDbProp(db, false) )
			CurrentQuality.link ( db.c_str() );
		else
		{
			// dummy link to ui:.....
			CurrentQuality.link("UI:DUMMY:QUALITY");
			CurrentQuality.setSInt32(0);
		}
	}

	// **** Bind the quantity
	{
		// Basic quantity
		string	db= Ctrl->getSheet()+":QUANTITY";
		if( NLGUI::CDBManager::getInstance()->getDbProp(db, false) )
			CurrentQuantity.link ( db.c_str() );
		else
		{
			// dummy link to ui:.....
			CurrentQuantity.link("UI:DUMMY:QUANTITY");
			CurrentQuantity.setSInt32(0);
		}
	}

	// **** Bind the price
	if (zeFather->priceWanted())
	{
		// Basic price
		string	priceDB= Ctrl->getSheet()+":PRICE";
		if( NLGUI::CDBManager::getInstance()->getDbProp(priceDB, false) )
			CurrentPrice.link ( priceDB.c_str() );
		else
		{
			// dummy link to ui:.....
			CurrentPrice.link("UI:DUMMY:PRICE");
			CurrentPrice.setSInt32(0);
		}

		// Faction Type
		string	factionTypeDB= Ctrl->getSheet()+":FACTION_TYPE";
		if( NLGUI::CDBManager::getInstance()->getDbProp(factionTypeDB, false) )
			CurrentFactionType.link ( factionTypeDB.c_str() );
		else
		{
			// dummy link to ui:.....
			CurrentFactionType.link("UI:DUMMY:FACTION_TYPE");
			CurrentFactionType.setSInt32(0);
		}

		// Faction Point Price
		string	factionPointPriceDB= Ctrl->getSheet()+":PRICE";
		if( NLGUI::CDBManager::getInstance()->getDbProp(factionPointPriceDB, false) )
			CurrentFactionPointPrice.link ( factionPointPriceDB.c_str() );
		else
		{
			// dummy link to ui:.....
			CurrentFactionPointPrice.link("UI:DUMMY:FACTION_TYPE");
			CurrentFactionPointPrice.setSInt32(0);
		}
	}

	// **** Bind the seller type / retire price
	if (zeFather->sellerTypeWanted())
	{
		// seller type
		string	db= Ctrl->getSheet()+":SELLER_TYPE";
		if( NLGUI::CDBManager::getInstance()->getDbProp(db, false) )
			CurrentSellerType.link ( db.c_str() );
		else
		{
			// dummy link to ui:.....
			CurrentSellerType.link("UI:DUMMY:SELLER_TYPE");
			CurrentSellerType.setSInt32(0);
		}

		// Retire price (only valid if sellerType is User or ResaleAndUser)
		db= Ctrl->getSheet()+":PRICE_RETIRE";
		if( NLGUI::CDBManager::getInstance()->getDbProp(db, false) )
			CurrentPriceRetire.link ( db.c_str() );
		else
		{
			// dummy link to ui:.....
			CurrentPriceRetire.link("UI:DUMMY:PRICE_RETIRE");
			CurrentPriceRetire.setSInt32(0);
		}

		// Resale Time Left (only valid if sellerType is User or ResaleAndUser)
		db= Ctrl->getSheet()+":RESALE_TIME_LEFT";
		if( NLGUI::CDBManager::getInstance()->getDbProp(db, false) )
			CurrentResaleTimeLeft.link ( db.c_str() );
		else
		{
			// dummy link to ui:.....
			CurrentResaleTimeLeft.link("UI:DUMMY:RESALE_TIME_LEFT");
			CurrentResaleTimeLeft.setSInt32(0);
		}

		// VendorNameId
		db= Ctrl->getSheet()+":VENDOR_NAMEID";
		if( NLGUI::CDBManager::getInstance()->getDbProp(db, false) )
			CurrentVendorNameId.link ( db.c_str() );
		else
		{
			// dummy link to ui:.....
			CurrentVendorNameId.link("UI:DUMMY:VENDOR_NAMEID");
			CurrentVendorNameId.setSInt32(0);
		}
	}

	// **** Classic+: views of the mount row under a teleport ticket of an NPC
	CInterfaceGroup *list = zeFather->getListGroup();
	if (list && Text && (zeFather->getSellerTypeFilter() == NPC || zeFather->getSellerTypeFilter() == NPCAndResale || zeFather->getSellerTypeFilter() == None))
	{
		const std::string base = list->getId() + ":mount";
		MountSellerKnown = zeFather->sellerTypeWanted();

		// the icon of the ticket (back, then the mount in the middle of it): same size and place as the ticket's own icon
		MountIconBack = new CViewBitmap(CViewBase::TCtorParam());
		MountIconBack->setId(base + "iconback" + toString(index));
		MountIconBack->setParent(list);
		MountIconBack->setParentPos(list);
		MountIconBack->setParentPosRef(Hotspot_TL);
		MountIconBack->setPosRef(Hotspot_TL);
		MountIconBack->setTexture("w_slot_item.tga");	// the sunken slot of an item
		MountIconBack->setScale(true);
		MountIconBack->setActive(false);
		list->addView(MountIconBack);

		MountIcon = new CViewBitmap(CViewBase::TCtorParam());
		MountIcon->setId(base + "icon" + toString(index));
		MountIcon->setParent(list);
		MountIcon->setParentPos(list);
		MountIcon->setParentPosRef(Hotspot_TL);
		MountIcon->setPosRef(Hotspot_TL);
		MountIcon->setTexture("mektoub_steed.tga");	// the icon of a mektoub mount ticket
		MountIcon->setScale(true);
		MountIcon->setModulateGlobalColor(false);	// as an item icon: not tinted by the interface colour
		MountIcon->setActive(false);
		list->addView(MountIcon);

		MountText = new CViewText(CViewBase::TCtorParam());
		MountText->setId(base + "text" + toString(index));
		MountText->setParent(list);
		MountText->setParentPos(list);
		MountText->setParentPosRef(Hotspot_TL);
		MountText->setPosRef(Hotspot_TL);
		MountText->setActive(false);
		MountText->setFontSize(Text->getFontSize());
		MountText->setColor(Text->getColor());
		MountText->setShadow(Text->getShadow());
		MountText->setShadowOutline(Text->getShadowOutline());
		MountText->setLineMaxW(Text->getLineMaxW());
		MountText->setMultiLine(Text->getMultiLine());
		if (MountText->getMultiLine())
			MountText->setMultiLineSpace(Text->getMultiLineSpace());
		list->addView(MountText);

		MountButton = new CCtrlButton(CViewBase::TCtorParam());
		MountButton->setId(base + "but" + toString(index));
		MountButton->setParent(list);
		MountButton->setParentPos(list);
		MountButton->setParentPosRef(Hotspot_TL);
		MountButton->setPosRef(Hotspot_TL);
		MountButton->setActive(false);
		MountButton->setTexture("blank.tga");
		MountButton->setTexturePushed("blank.tga");
		MountButton->setTextureOver("blank.tga");
		MountButton->setColor(zeFather->_OverColorNormal);
		MountButton->setColorPushed(zeFather->_OverColorPushed);
		MountButton->setColorOver(zeFather->_OverColorOver);
		MountButton->setScale(true);
		MountButton->setType(CCtrlButton::PushButton);
		MountButton->setActionOnLeftClick("botchat_summon_mount_row");
		list->addCtrl(MountButton);

		// over the icon, as the tooltip of an item icon: what the row does
		MountIconCtrl = new CCtrlButton(CViewBase::TCtorParam());
		MountIconCtrl->setId(base + "iconhelp" + toString(index));
		MountIconCtrl->setParent(list);
		MountIconCtrl->setParentPos(list);
		MountIconCtrl->setParentPosRef(Hotspot_TL);
		MountIconCtrl->setPosRef(Hotspot_TL);
		MountIconCtrl->setActive(false);
		MountIconCtrl->setTexture("blank.tga");
		MountIconCtrl->setTexturePushed("blank.tga");
		MountIconCtrl->setTextureOver("blank.tga");
		MountIconCtrl->setColor(NLMISC::CRGBA(0, 0, 0, 0));
		MountIconCtrl->setColorPushed(NLMISC::CRGBA(0, 0, 0, 0));
		MountIconCtrl->setColorOver(NLMISC::CRGBA(0, 0, 0, 0));
		MountIconCtrl->setScale(true);
		MountIconCtrl->setType(CCtrlButton::PushButton);
		MountIconCtrl->setActionOnLeftClick("botchat_summon_mount_row");
		MountIconCtrl->setInstantContextHelp(zeFather->wantInstantContextHelp());
		list->addCtrl(MountIconCtrl);
	}
}

// ***************************************************************************
// the child is a teleport ticket of an NPC, which gets a mount row
bool CDBGroupListSheetTrade::CSheetChildTrade::hasMountRow() const
{
	if (MountButton == nullptr || Ctrl == nullptr || Ctrl->getSheetId() == 0)
		return false;
	// a list without seller types (an altar's pacts) shows only the NPC's own items
	if (MountSellerKnown && LastSellerType != BOTCHATTYPE::NPC)
		return false;
	const CItemSheet *pIS = Ctrl->asItemSheet();
	return pIS != nullptr && pIS->Family == ITEMFAMILY::TELEPORT;
}

// ***************************************************************************
// the price displayed on the row of the ticket (what the server charges for the mount)
uint32 CDBGroupListSheetTrade::CSheetChildTrade::getMountPrice(CDBGroupListSheetText *pFather) const
{
	CDBGroupListSheetTrade *zeFather = safe_cast<CDBGroupListSheetTrade*>(pFather);
	if (LastPrice <= 0)
		return 0;
	float priceFactor = 1.0f;
	if (zeFather->applyFamePriceFactor())
		priceFactor = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:TRADING:FAME_PRICE_FACTOR")->getValue16()/10000.0f;
	return (uint32)(LastPrice * priceFactor);
}

// ***************************************************************************
uint CDBGroupListSheetTrade::CSheetChildTrade::getExtraRows(CDBGroupListSheetText * /* pFather */)
{
	return hasMountRow() ? 1 : 0;
}

// ***************************************************************************
void CDBGroupListSheetTrade::CSheetChildTrade::updateLayout(CDBGroupListSheetText *pFather)
{
	if (MountButton == nullptr)
		return;
	const bool show = hasMountRow();
	MountIconBack->setActive(show);
	MountIcon->setActive(show);
	MountText->setActive(show);
	MountButton->setActive(show);
	if (!show)
		return;

	const sint32 deltaX = getDeltaX(pFather);
	const sint32 rowY = -ExtraYItem * pFather->getHSlot();
	const CItemSheet *pIS = Ctrl->asItemSheet();
	const bool isKaravan = pIS->Teleport.Type == TELEPORT_TYPES::KARAVAN;
	const sint32 iconX = pFather->getXItem() + deltaX;
	const sint32 iconY = pFather->getYItem() + rowY;
	// the icon of a mektoub mount ticket on a sunken item slot, the size of the ticket icon
	const sint32 iconW = Ctrl->getW(), iconH = Ctrl->getH();
	const sint32 mountSize = std::min(iconW, iconH);
	MountIconBack->setActive(show);
	MountIconBack->setX(iconX);
	MountIconBack->setY(iconY);
	MountIconBack->setW(iconW);
	MountIconBack->setH(iconH);
	MountIcon->setX(iconX + (iconW - mountSize) / 2);
	MountIcon->setY(iconY - (iconH - mountSize) / 2);
	MountIcon->setW(mountSize);
	MountIcon->setH(mountSize);
	MountText->setX(pFather->getXText() + deltaX);
	MountText->setY(pFather->getYText() + rowY);
	MountText->setLineMaxW(min((sint32)(pFather->getListGroup()->getWReal() - (pFather->getXText() + deltaX)), (sint32)MountText->getLineMaxW()), false);
	MountButton->setX(0);
	MountButton->setY(rowY);
	MountButton->setW(pFather->getListGroup()->getWReal());
	MountButton->setH(pFather->getHSlot());
	MountIconCtrl->setActive(show);
	MountIconCtrl->setX(iconX);
	MountIconCtrl->setY(iconY);
	MountIconCtrl->setW(iconW);
	MountIconCtrl->setH(iconH);

	// the price shown on the row of the ticket above
	MountPrice = getMountPrice(pFather);
	const std::string &name = CI18N::get(isKaravan ? "uiBCSummonMountKaravan" : "uiBCSummonMountKami");
	MountIconCtrl->setDefaultContextHelp(CI18N::get(isKaravan ? "uiBCSummonMountKaravanTip" : "uiBCSummonMountKamiTip"));
	std::string text = "@{FFFF}" + name + "\n" + CI18N::get("uiBotChatPrice")
		+ NLMISC::formatThousands(toString(MountPrice));
	if (text != MountTextCache)
	{
		MountTextCache = text;
		MountText->setTextFormatTaged(text);
	}
}

// ***************************************************************************
void CDBGroupListSheetTrade::CSheetChildTrade::hide(CDBGroupListSheetText *pFather)
{
	CSheetChild::hide(pFather);
	if (MountButton != nullptr)
	{
		MountIconBack->setActive(false);
		MountIcon->setActive(false);
		MountText->setActive(false);
		MountButton->setActive(false);
		MountIconCtrl->setActive(false);
	}
}

// ***************************************************************************
bool CDBGroupListSheetTrade::CSheetChildTrade::isInvalidated(CDBGroupListSheetText *pFather)
{
	CDBGroupListSheetTrade *zeFather = safe_cast<CDBGroupListSheetTrade*>(pFather);

	// quality change
	if( CurrentQuality.getSInt32() != LastQuality )
		return true;

	// quantity change
	if( CurrentQuantity.getSInt32() != LastQuantity )
		return true;

	// if wantPrice
	if( zeFather->priceWanted() )
	{
		// if some price changed, must update too
		if( CurrentPrice.getSInt32() != LastPrice )
			return true;
		if( CurrentFactionType.getSInt32() != LastFactionType )
			return true;
		if( CurrentFactionPointPrice.getSInt32() != LastFactionPointPrice )
			return true;
	}

	// if reseller filter
	if (zeFather->sellerTypeWanted())
	{
		if( CurrentSellerType.getSInt32() != LastSellerType )
			return true;
		if( CurrentPriceRetire.getSInt32() != LastPriceRetire )
			return true;
		if( CurrentResaleTimeLeft.getSInt32() != LastResaleTimeLeft )
			return true;
		if( (uint32)CurrentVendorNameId.getSInt32() != LastVendorNameId )
			return true;
	}

	return false;
}

// ***************************************************************************
void CDBGroupListSheetTrade::CSheetChildTrade::update(CDBGroupListSheetText *pFather)
{
	H_AUTO(CDBGroupListSheetTrade_update);
	CDBGroupListSheetTrade *zeFather = safe_cast<CDBGroupListSheetTrade*>(pFather);

	LastQuality= CurrentQuality.getSInt32();
	LastQuantity= CurrentQuantity.getSInt32();

	if (zeFather->priceWanted())
	{
		LastPrice = CurrentPrice.getSInt32();
		LastFactionType = CurrentFactionType.getSInt32();
		LastFactionPointPrice = CurrentFactionPointPrice.getSInt32();
	}

	if (zeFather->sellerTypeWanted())
	{
		LastSellerType = CurrentSellerType.getSInt32();
		LastPriceRetire = CurrentPriceRetire.getSInt32();
		LastResaleTimeLeft = CurrentResaleTimeLeft.getSInt32();
		if( LastVendorNameId != (uint32)CurrentVendorNameId.getSInt32() )
		{
			VendorNameString.erase();
			LastVendorNameId = CurrentVendorNameId.getSInt32();
			if( LastVendorNameId == 0 )
				zeFather->VendorNameIdToUpdate.erase( this );
			else
				zeFather->VendorNameIdToUpdate.insert( this );
		}
	}
}

// ***************************************************************************
void CDBGroupListSheetTrade::CSheetChildTrade::updateViewText(CDBGroupListSheetText *pFather)
{
	H_AUTO(CDBGroupListSheetTrade_updateViewText);
	std::string text;
	Ctrl->getContextHelp(text);
	TicketName = text.substr(0, text.find('\n'));
	// Append first the type of the sheet to select
	switch ( Ctrl->getSheetCategory() )
	{
		case CDBCtrlSheet::Item:		break;		// none for item. consider useless
		case CDBCtrlSheet::Pact:		text= CI18N::get("uiBotChatPact") + text; break;
		case CDBCtrlSheet::Skill:		text= CI18N::get("uiBotChatSkill") + text; break;
		case CDBCtrlSheet::GuildFlag:	text= CI18N::get("uiBotChatSkill") + text; break;
		case CDBCtrlSheet::Phrase:		text= CI18N::get("uiBotChatPhrase") + text; break;
		default: break;
	}

	// For outpost building get description from string manager
	if(Ctrl->getType() == CCtrlSheetInfo::SheetType_OutpostBuilding)
	{
		const COutpostBuildingSheet *pOBS = Ctrl->asOutpostBuildingSheet();
		if (pOBS != nullptr)
		{
			STRING_MANAGER::CStringManagerClient *pSMC = STRING_MANAGER::CStringManagerClient::instance();
			text += string("\n") + pSMC->getOutpostBuildingLocalizedDescription(CSheetId(Ctrl->getSheetId()));
			text += "\n" + CI18N::get("uiBotChatPrice") + NLMISC::formatThousands(toString(pOBS->CostDapper));
			text += CI18N::get("uiBotChatTime") + toString(pOBS->CostTime/60) + CI18N::get("uiBotChatTimeMinute");
			if ((pOBS->CostTime % 60) != 0)
				text += toString(pOBS->CostTime%60) + CI18N::get("uiBotChatTimeSecond");
		}
	}

	// For Phrase, if combat, add Weapon compatibility
	if(Ctrl->getSheetCategory() == CDBCtrlSheet::Phrase)
	{
		// For combat action, Append weapon restriction
		string	weaponRestriction;
		CSPhraseManager	*pPM= CSPhraseManager::getInstance();
		bool melee,range;
		pPM->getCombatWeaponRestriction(weaponRestriction, Ctrl->getSheetId(),melee,range);
		// don't add also if no combat restriction
		if(!weaponRestriction.empty() && weaponRestriction!=CI18N::get("uiawrSF"))
		{
			weaponRestriction= CI18N::get("uiPhraseWRHeader") + weaponRestriction;
			text+= "\n" + weaponRestriction;
		}
	}

	// Get the Text color
	std::string colorTag("@{FFFF}");
	if(Ctrl->getType() == CCtrlSheetInfo::SheetType_Item)
	{
		if(!Ctrl->checkItemRequirement())
			colorTag= CI18N::get("uiItemCannotUseColor");
	}

	// For item, add some information
	if(Ctrl->getType() == CCtrlSheetInfo::SheetType_Item)
	{
		const CItemSheet *pIS = Ctrl->asItemSheet();
		if(pIS)
		{
			// Add craft info for MP
			if(pIS->Family==ITEMFAMILY::RAW_MATERIAL)
			{
				string	ipList;
				pIS->getItemPartListAsText(ipList);
				if(ipList.empty())
				{
					if(pIS->isUsedAsCraftRequirement())
						text+= "\n" + CI18N::get("uiItemMpCraftRequirement");
					else
						text+= "\n" + CI18N::get("uiItemMpNoCraft");
				}
				else
					text+= "\n" + CI18N::get("uiItemMpCanCraft") + ipList;
			}
		}
	}

	// get the price
	CDBGroupListSheetTrade *zeFather = safe_cast<CDBGroupListSheetTrade*>(pFather);
	if (zeFather->priceWanted())
	{
		if(Ctrl->getSheetCategory() == CDBCtrlSheet::Phrase)
		{
			if (LastPrice != -1)
				text+= "\n" + CI18N::get("uiBotChatSkillPointCost") + toString(LastPrice);
			else
				text+= "\n" + CI18N::get("uiBotChatSkillPointCostNotReceived");
		}
		else
		{
			bool	guildOption= false;

			// Special case if its a guild option
			if (Ctrl->getType() == CCtrlSheetInfo::SheetType_Item)
			{
				const CItemSheet *pIS = Ctrl->asItemSheet();
				if (pIS && pIS->Family == ITEMFAMILY::GUILD_OPTION)
				{
					// Classic+: no skill point line when the option costs none (apartments)
					if (pIS->GuildOption.XPCost > 0)
						text+= "\n" + CI18N::get("uiBotChatSkillPointCost") + toString(pIS->GuildOption.XPCost);
					text+= "\n" + CI18N::get("uiBotChatPrice") + NLMISC::formatThousands(toString(getGuildOptionMoneyCost(pIS)));
					guildOption= true;

				}
			}

			// if not a guild option
			if(!guildOption)
			{
				if (LastPrice != -1)
				{
					const CItemSheet *pIS = Ctrl->asItemSheet();

					uint	factor= 1;
					if(zeFather->getMultiplyPriceByQuantityFlag())
						factor= LastQuantity;

					// factor on price
					float priceFactor = 1.0f;

					// Append std price
					bool	displayMulPrice= pIS && pIS->Stackable>1 && zeFather->getMultiplyPriceByQuantityFlag();
					// If seller type wanted, don't mul price if the item comes from a NPC
					if(zeFather->sellerTypeWanted() && LastSellerType==BOTCHATTYPE::NPC)
						displayMulPrice= false;

					// check if we should apply fame factor
					if( zeFather->applyFamePriceFactor() )
					{
						priceFactor = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:TRADING:FAME_PRICE_FACTOR")->getValue16()/10000.0f;
					}

					// display with correct format
					if (LastPrice > 0)
					{
						if(displayMulPrice)
							text+= "\n" + CI18N::get("uiBotChatPrice") + NLMISC::formatThousands(toString(sint32(LastPrice * priceFactor))) + " ("
								+ NLMISC::formatThousands(toString( sint32(factor) * sint32(LastPrice * priceFactor) )) + ")";
						else
							text+= "\n" + CI18N::get("uiBotChatPrice") + NLMISC::formatThousands(toString( sint32(factor * LastPrice * priceFactor) ));
					}

					if ((LastFactionPointPrice != 0) && (LastFactionType >= PVP_CLAN::BeginClans) && (LastFactionType <= PVP_CLAN::EndClans))
					{
						// Classic+: the faction is not named, a merchant only sells for its own. The text of the points starts
						// with the full stop that ends the price
						std::string pointsText = CI18N::get("uiBotChatFactionPointPrice");
						if (LastPrice <= 0)
						{
							text += "\n";
							pointsText.erase(0, std::min(pointsText.find_first_not_of(". "), pointsText.size()));
						}
						text += pointsText + NLMISC::formatThousands(toString(LastFactionPointPrice));
					}

					// some additional info for resale
					if(zeFather->sellerTypeWanted())
					{
						// Append retire price if reseller type OK (only if the item belongs to the player)
						if(LastSellerType == BOTCHATTYPE::User || LastSellerType == BOTCHATTYPE::ResaleAndUser ||
							LastSellerType == BOTCHATTYPE::UserRetirable || LastSellerType == BOTCHATTYPE::ResaleAndUserRetirable )
						{
							// append price
							if(pIS && pIS->Stackable>1 && zeFather->getMultiplyPriceByQuantityFlag())
								text+= CI18N::get("uiBotChatRetirePrice") + NLMISC::formatThousands(toString(LastPriceRetire)) + " ("
									+ NLMISC::formatThousands(toString(factor * LastPriceRetire)) + ")";
							else
								text+= CI18N::get("uiBotChatRetirePrice") + NLMISC::formatThousands(toString(factor * LastPriceRetire));
							// set resale time left
							std::string	fmt= CI18N::get("uiBotChatResaleTimeLeft");
							strFindReplace(fmt, "%d", toString(LastResaleTimeLeft/RYZOM_DAY_IN_HOUR));
							strFindReplace(fmt, "%h", toString(LastResaleTimeLeft%RYZOM_DAY_IN_HOUR));
							text+= "\n" + fmt;
							// force special color (according if retirable or not)
							if(LastSellerType == BOTCHATTYPE::UserRetirable || LastSellerType == BOTCHATTYPE::ResaleAndUserRetirable)
								colorTag= CI18N::get("uiItemUserSellColor");
							else
								colorTag= CI18N::get("uiItemUserSellColorNotRetirable");
						}

						// Classic+: no "(NPC item)" tag any more
						// display the name of the vendor (not if this is the player himself, to avoid flood)
						if (LastSellerType == BOTCHATTYPE::Resale)
						{
							text+= "\n" + CI18N::get("uiBotChatVendorTag") + VendorNameString;
						}
					}
				}
				else
				{
					// If comes from User List, -1 means "Already Sold"
					if(zeFather->sellerTypeWanted() &&
						(LastSellerType == BOTCHATTYPE::User || LastSellerType == BOTCHATTYPE::UserRetirable) )
					{
						text+= "\n" + CI18N::get("uiItemSold");
						// force special color
						colorTag= CI18N::get("uiItemSoldColor");
					}
					// error case
					else
					{
						text+= "\n" + CI18N::get("uiPriceNotReceived");
					}
				}
			}
		}
	}

	// setup color and text
	text= colorTag + text;
	Text->setTextFormatTaged(text);
}

// ***************************************************************************
bool CDBGroupListSheetTrade::CSheetChildTrade::isSheetValid(CDBGroupListSheetText *pFather)
{
	H_AUTO(CDBGroupListSheetTrade_isSheetValid);
	if (!CSheetChild::isSheetValid(pFather))
		return false;

	// Check if the item is saleable by the player
	CDBGroupListSheetTrade	*father= safe_cast<CDBGroupListSheetTrade*>(pFather);
	if(father->testDropOrSell())
	{
		const CItemSheet *pIS = Ctrl->asItemSheet();
		if ((pIS != nullptr) && (!pIS->DropOrSell))
			return false;
		// test if this whole family of items can be sold
		if((pIS != nullptr) && !ITEMFAMILY::isSellableByPlayer(pIS->Family) )
			return false;
	}

	// Check if the player do not wear this item
	if (Ctrl->getSecondIndexInDB()==INVENTORIES::bag)
	{
		CInventoryManager *pInv = CInventoryManager::getInstance();
		if (pInv->isBagItemWeared(Ctrl->getIndexInDB()))
			return false;
	}

	// Locked by owner; cannot trade
	if (Ctrl->getLockedByOwner())
	{
		return false;
	}

	// Check seller type?
	TSellerTypeFilter		stf= father->getSellerTypeFilter();
	if( stf != None)
	{
		// If NPC filter, display only NPC SELLER_TYPE
		if( stf==NPC && LastSellerType!=BOTCHATTYPE::NPC)
			return false;
		// If Resale filter, display both Resale and ResaleAndUser SELLER_TYPE
		if( stf==Resale && LastSellerType!=BOTCHATTYPE::Resale &&
			LastSellerType!=BOTCHATTYPE::ResaleAndUser &&
			LastSellerType!=BOTCHATTYPE::ResaleAndUserRetirable
			)
			return false;
		// If User filter, display only User SELLER_TYPE
		if( stf==User && LastSellerType!=BOTCHATTYPE::User &&
			LastSellerType!=BOTCHATTYPE::UserRetirable
			)
			return false;
		// If NPCAndResale filter, display both NPC, Resale and ResaleAndUser SELLER_TYPE
		if( stf==NPCAndResale &&
			LastSellerType!=BOTCHATTYPE::Resale &&
			LastSellerType!=BOTCHATTYPE::ResaleAndUser &&
			LastSellerType!=BOTCHATTYPE::ResaleAndUserRetirable &&
			LastSellerType!=BOTCHATTYPE::NPC
			)
			return false;
	}

	const CSPhraseSheet	*phraseSheet = Ctrl->asSPhraseSheet();

	/*
	if (phraseSheet)
	{
		nlwarning("Phrase sheet");
		nlwarning("============");
		for (uint k = 0; k < phraseSheet->Bricks.size(); ++k)
		{
			CSBrickSheet *bs = dynamic_cast<CSBrickSheet *>(SheetMngr.get(phraseSheet->Bricks[k]));
			if (bs)
			{
				nlwarning("Brick %d has type %s", (int) k, BRICK_TYPE::toString(bs->getBrickType()).c_str());
			}
			else
			{	
				nlwarning("Brick %d : not a brick sheet", (int) k);
			}
		}
	}
	*/	

	if (phraseSheet)
	{
		switch(father->getSellerTypeFilter())
		{
			case TrainerAction:
				return (!isUpgradePhrase(*phraseSheet)) && (!isPowerPhrase(*phraseSheet)) && (!isCaracPhrase(*phraseSheet));
			break;
			case TrainerUpgrade:
				return isUpgradePhrase(*phraseSheet);
			break;
			case TrainerPower:
				return isPowerPhrase(*phraseSheet);
			break;
			case TrainerCarac:
				return isCaracPhrase(*phraseSheet);
			break;
			default:
			break;
		}
	}
		


	return true;
}

// ***************************************************************************
bool CDBGroupListSheetTrade::isUpgradePhrase(const CSPhraseSheet &phrase)
{
	// An upgrade phrase has no root brick in it
	for (uint k = 0; k < phrase.Bricks.size(); ++k)
	{
		CSBrickSheet *bs = dynamic_cast<CSBrickSheet *>(SheetMngr.get(phrase.Bricks[k]));
		if (bs && bs->isRoot()) return false;
	}
	return !isCaracPhrase(phrase);
}

// ***************************************************************************
bool CDBGroupListSheetTrade::isPowerPhrase(const CSPhraseSheet &phrase)
{
	for (uint k = 0; k < phrase.Bricks.size(); ++k)
	{
		CSBrickSheet *bs = dynamic_cast<CSBrickSheet *>(SheetMngr.get(phrase.Bricks[k]));
		if (bs && bs->getBrickType() != BRICK_TYPE::SPECIAL_POWER) return false;
	}
	return true;
}

// ***************************************************************************
bool CDBGroupListSheetTrade::isCaracPhrase(const CSPhraseSheet &phrase)
{
	for (uint k = 0; k < phrase.Bricks.size(); ++k)
	{
		CSBrickSheet *bs = dynamic_cast<CSBrickSheet *>(SheetMngr.get(phrase.Bricks[k]));
		if (bs && bs->getBrickType() == BRICK_TYPE::TRAINING) return true;
	}
	return false;
}


// ***************************************************************************
// CDBGroupListSheetTrade
// ***************************************************************************

// ***************************************************************************
CDBGroupListSheetTrade::CDBGroupListSheetTrade(const TCtorParam &param)
:	CDBGroupListSheetText(param)
{
	_WantPrice= false;
	_MultiplyPriceByQuantity= false;
	_TestDropOrSell= false;
	_SellerTypeFilter= None;
	_ApplyFamePriceFactor = false;

	// **** keep link to fame price factor leaf
	_FamePriceFactorLeaf = NLGUI::CDBManager::getInstance()->getDbProp("SERVER:TRADING:FAME_PRICE_FACTOR");
	_LastFamePriceFactor = _FamePriceFactorLeaf->getValue16();
}
// ***************************************************************************
CDBGroupListSheetTrade::~CDBGroupListSheetTrade()
{
}

// ***************************************************************************
bool CDBGroupListSheetTrade::parse (xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	if(!CDBGroupListSheetText::parse(cur, parentGroup))
		return false;

	// read params
	CXMLAutoPtr prop;

	// price?
	prop= (char*) xmlGetProp( cur, (xmlChar*)"want_price" );
	if (prop)	_WantPrice = convertBool (prop);
	// multiply price by quantity ?
	prop= (char*) xmlGetProp( cur, (xmlChar*)"multiply_price_by_quantity" );
	if (prop)	_MultiplyPriceByQuantity = convertBool (prop);
	// _TestDropOrSell ?
	prop= (char*) xmlGetProp( cur, (xmlChar*)"test_drop_or_sell" );
	if (prop)	_TestDropOrSell = convertBool (prop);
	// apply fame price factor or not
	prop= (char*) xmlGetProp( cur, (xmlChar*)"apply_fame_price_factor" );
	if (prop)	_ApplyFamePriceFactor = convertBool (prop);
	// filter_seller_type
	_SellerTypeFilter= None;
	prop= (char*) xmlGetProp( cur, (xmlChar*)"filter_seller_type" );
	if(prop)
	{
		string	lwrFilter= toLowerAscii(std::string((const char *)prop));
		if(lwrFilter=="npc")
			_SellerTypeFilter= NPC;
		else if(lwrFilter=="resale")
			_SellerTypeFilter= Resale;
		else if(lwrFilter=="user")
			_SellerTypeFilter= User;
		else if(lwrFilter=="npc_and_resale")
			_SellerTypeFilter= NPCAndResale;
		else if(lwrFilter=="action")
			_SellerTypeFilter= TrainerAction;
		else if(lwrFilter=="upgrade")
			_SellerTypeFilter= TrainerUpgrade;
		else if(lwrFilter=="power")
			_SellerTypeFilter= TrainerPower;
		else if(lwrFilter=="carac")
			_SellerTypeFilter= TrainerCarac;
	}
	return true;
}

// ***************************************************************************
void CDBGroupListSheetTrade::checkCoords ()
{
	CDBGroupListSheetText::checkCoords();

	STRING_MANAGER::CStringManagerClient *pSMC = STRING_MANAGER::CStringManagerClient::instance();

	bool	mustUpdateCoords= false;

	// test each child to update each frame, if need to update text id
	for( set< CSheetChildTrade *>::iterator it = VendorNameIdToUpdate.begin(); it != VendorNameIdToUpdate.end(); )
	{
		CSheetChildTrade * cst = (*it);
		// String result
		string result;
		if( pSMC->getString ( cst->LastVendorNameId, result) )
		{
			cst->VendorNameString = CEntityCL::removeShardFromName(result);
			set< CSheetChildTrade *>::iterator itTmp = it;
			++it;
			VendorNameIdToUpdate.erase(itTmp);
			cst->NeedUpdateText= true;
			mustUpdateCoords= true;
		}
		else
		{
			++it;
		}
	}

	// invalidate coords if one of the child need it
	if(mustUpdateCoords)
		invalidateCoords();
}

void CDBGroupListSheetTrade::sort()
{
	vector<SSortStruct> vTemp;

	vTemp.resize (_SheetChildren.size());

	uint i;
	for (i = 0; i < _SheetChildren.size(); ++i)
	{
		vTemp[i].SheetText = _SheetChildren[i];

		CDBCtrlSheet	*ctrl= _SheetChildren[i]->Ctrl;
		initStructForItemSort (vTemp, ctrl->getSheetId(), ctrl->getQuality(), i, ctrl->getIndexInDB());
	}

	std::sort(vTemp.begin(), vTemp.end());

	for (i = 0; i < _SheetChildren.size(); ++i)
	{
		_SheetChildren[i] = vTemp[i].SheetText;
	}
}

bool CDBGroupListSheetTrade::needCheckAllItems()
{
	if (_LastFamePriceFactor != _FamePriceFactorLeaf->getValue16())
	{
		_LastFamePriceFactor = _FamePriceFactorLeaf->getValue16();
		return true;
	}

	return CDBGroupListSheetText::needCheckAllItems();
}


// ***************************************************************************
// Classic+: the window of a mount escort, and the pages it can be opened from
static const char *WIN_SUMMON_MOUNT = "ui:interface:bot_chat_summon_mount";
static const char *WIN_BOT_CHAT_BUY = "ui:interface:bot_chat_buy";
static const char *WIN_BOT_CHAT_TRADE = "ui:interface:bot_chat_trade";

// ***************************************************************************
void CDBGroupListSheetTrade::onMountRowClicked(CCtrlBase *caller)
{
	for (uint i = 0; i < _SheetChildren.size(); ++i)
	{
		CSheetChildTrade *child = static_cast<CSheetChildTrade *>(_SheetChildren[i]);
		if (child->MountButton != caller && child->MountIconCtrl != caller)
			continue;
		if (!child->hasMountRow())
			return;

		// ask first, in a window that looks like the buy window of an item: it costs the price shown for the ticket
		const CItemSheet *pIS = child->Ctrl->asItemSheet();
		const bool isKaravan = pIS != nullptr && pIS->Teleport.Type == TELEPORT_TYPES::KARAVAN;
		CWidgetManager *pWM = CWidgetManager::getInstance();
		CGroupContainer *win = dynamic_cast<CGroupContainer *>(pWM->getElementFromId(WIN_SUMMON_MOUNT));
		if (win == nullptr)
			return;
		const std::string name = CI18N::get(isKaravan ? "uiBCSummonMountKaravan" : "uiBCSummonMountKami");
		const std::string price = NLMISC::formatThousands(toString(child->MountPrice));
		win->setTitle(name);

		// the icon: same size as the ticket icon, the mount on a sunken slot, not tinted
		const sint32 iconW = child->Ctrl->getW(), iconH = child->Ctrl->getH();
		const std::string header = std::string(WIN_SUMMON_MOUNT) + ":header_opened:";
		for (const char *iconId : { "icon_back", "icon" })
		{
			CViewBitmap *icon = dynamic_cast<CViewBitmap *>(pWM->getElementFromId(header + iconId));
			if (icon)
			{
				icon->setW(iconW);
				icon->setH(iconH);
				icon->setModulateGlobalColor(false);
			}
		}

		// unit value and price are the same, one escort
		for (const char *priceId : { "standard_price:unit_price:item_price:val1", "standard_price:total_price:item_price:val1" })
		{
			CViewText *val = dynamic_cast<CViewText *>(pWM->getElementFromId(header + priceId));
			if (val)
				val->setText(price);
		}
		CViewText *help = dynamic_cast<CViewText *>(pWM->getElementFromId(header + "scroll_text:text_list:help_text"));
		if (help)
			help->setText(CI18N::get(isKaravan ? "uiBCSummonMountKaravanTip" : "uiBCSummonMountKamiTip"));

		// BUY runs the summon with this ticket
		CCtrlTextButton *ok = dynamic_cast<CCtrlTextButton *>(win->getCtrl("ok"));
		if (ok)
		{
			ok->setText(CI18N::get("uiBuy"));
			ok->setParamsOnLeftClick("ticket=" + toString((uint32)child->Ctrl->getSheetId()));
		}

		// modal over the page that lists the tickets
		CInterfaceGroup *buyPage = dynamic_cast<CInterfaceGroup *>(pWM->getElementFromId(WIN_BOT_CHAT_BUY));
		const bool buyActive = buyPage != nullptr && buyPage->getActive();
		win->setActive(true);
		win->updateCoords();
		win->center();
		win->setModalParentList(buyActive ? WIN_BOT_CHAT_BUY : WIN_BOT_CHAT_TRADE);
		pWM->setTopWindow(win);
		return;
	}
}

// ***************************************************************************
// Classic+: click on the mount row under a teleport ticket (not the buy dialog of the ticket)
class CHandlerListSheetTradeMountRow : public IActionHandler
{
	virtual void execute (CCtrlBase *pCaller, const string & /* params */) NL_OVERRIDE
	{
		// the button is in the list group, whose parent is the list_sheet_trade
		if (!pCaller || !pCaller->getParent())
			return;
		CDBGroupListSheetTrade *list = dynamic_cast<CDBGroupListSheetTrade *>(pCaller->getParent()->getParent());
		if (list)
			list->onMountRowClicked(pCaller);
	}
};
REGISTER_ACTION_HANDLER(CHandlerListSheetTradeMountRow, "botchat_summon_mount_row");
