// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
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

#include "game_share/mission_desc.h"

#include "dbgroup_list_sheet_mission.h"
#include "nel/gui/view_text_id_formated.h"
#include "nel/misc/cdb_leaf.h"
#include "interface_manager.h"
#include "mission_reward_display.h"
#include "nel/gui/view_text.h"
#include "nel/gui/interface_group.h"

using namespace std;
using namespace NLMISC;

NLMISC_REGISTER_OBJECT(CViewBase, CDBGroupListSheetMission, std::string, "list_sheet_mission");


// **********************************************************************************
void CDBGroupListSheetMission::CSheetChildMission::init(CDBGroupListSheetText *pFather, uint index)
{
	// init my parent
	CSheetChild::init(pFather, index);

	// init the link to the database requesites
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CCDBNodeLeaf *pNL;
	string sTmp = Ctrl->getSheet()+":PREREQ_STATE";
	sTmp = "LOCAL:" + sTmp.substr(6,sTmp.size());
	pNL = NLGUI::CDBManager::getInstance()->getDbProp(sTmp, false);
	nlassert(pNL != NULL);
	CurrentPreReqState.link ( sTmp.c_str() );

	// Classic+: second line (type and rewards) under the title
	for (uint i = 0; i < CHugeListObs::NbMissionExtra; ++i)
		ExtraLeaves[i] = Ctrl && Ctrl->getRootBranch() ? dynamic_cast<CCDBNodeLeaf *>(Ctrl->getRootBranch()->getNode(ICDBNode::CTextId(CHugeListObs::getMissionExtraLeafName(i)), false)) : nullptr;
	CInterfaceGroup *list = pFather->getListGroup();
	if (list && Text)
	{
		Sub = new CViewText(CViewBase::TCtorParam());
		Sub->setId(list->getId() + ":sub" + toString(index));
		Sub->setParent(list);
		Sub->setParentPos(list);
		Sub->setParentPosRef(Hotspot_TL);
		Sub->setPosRef(Hotspot_TL);
		Sub->setActive(false);
		Sub->setFontSize(max(sint(8), sint(Text->getFontSize()) - 1));
		Sub->setShadow(true);
		Sub->setColor(CRGBA(200, 200, 200, 255));
		Sub->setMultiLine(false);
		list->addView(Sub);
	}
}

// **********************************************************************************
uint32 CDBGroupListSheetMission::CSheetChildMission::computeSignature() const
{
	uint32 sig = 17;
	for (uint i = 0; i < CHugeListObs::NbMissionExtra; ++i)
		sig = sig * 31 + (ExtraLeaves[i] ? (uint32) ExtraLeaves[i]->getValue32() : 0);
	return sig;
}

// **********************************************************************************
CViewText *CDBGroupListSheetMission::CSheetChildMission::createViewText() const
{
	// create a view text id because mission text is send by the server
	CViewTextIDFormated *vti = new CViewTextIDFormated(CViewBase::TCtorParam());
	if (Ctrl) vti->setDBLeaf(dynamic_cast<CCDBNodeLeaf *>(Ctrl->getRootBranch()->getNode(ICDBNode::CTextId("TEXT"))));
	else vti->setDBLeaf(nullptr);
	vti->setFormatString("$t");
	return vti;
}

// **********************************************************************************
bool CDBGroupListSheetMission::CSheetChildMission::isInvalidated(CDBGroupListSheetText * /* pFather */)
{
	uint8 newPreReqState = (uint8)CurrentPreReqState.getSInt32();

	if (CachePreReqState != newPreReqState)
		return true;
	if (CacheSignature != computeSignature())
		return true;

	return false;
}

// ***************************************************************************
void CDBGroupListSheetMission::CSheetChildMission::update(CDBGroupListSheetText *pFather)
{
	uint8 newPreReqState = (uint8)CurrentPreReqState.getSInt32();

	CachePreReqState = newPreReqState;
	CacheSignature = computeSignature();

	CSheetChild::update(pFather);
}

// **********************************************************************************
void CDBGroupListSheetMission::CSheetChildMission::updateViewText(CDBGroupListSheetText *pFather)
{
	CSheetChild::updateViewText(pFather);

	if ((Ctrl == nullptr) || (Text == nullptr)) return;
	CInterfaceManager *pIM = CInterfaceManager::getInstance();

	if (CachePreReqState == MISSION_DESC::PreReqFail)
	{
		// If mission prerequesits failed for miscellaneaous reasons : COLOR RED
		CRGBA color = CWidgetManager::getInstance()->getSystemOption(CWidgetManager::OptionCtrlSheetRedifyColor).getValColor();

		Ctrl->setGrayed(true);
		Ctrl->setSheetColor(color);

		color = CWidgetManager::getInstance()->getSystemOption(CWidgetManager::OptionCtrlTextRedifyColor).getValColor();
		Text->setColor(color);
	}
	else if (CachePreReqState == MISSION_DESC::PreReqFailAlreadyDone)
	{
		// If mission prerequesits failed because mission is already done : COLOR GREEN
		CRGBA color = CWidgetManager::getInstance()->getSystemOption(CWidgetManager::OptionCtrlSheetGreenifyColor).getValColor();

		Ctrl->setGrayed(true);
		Ctrl->setSheetColor(color);

		color = CWidgetManager::getInstance()->getSystemOption(CWidgetManager::OptionCtrlTextGreenifyColor).getValColor();
		Text->setColor(color);
	}
	else if (CachePreReqState == MISSION_DESC::PreReqFailRunning)
	{
		// If mission prerequesits failed because the mission is in progress : COLOR GRAY
		CRGBA color = CWidgetManager::getInstance()->getSystemOption(CWidgetManager::OptionCtrlSheetGrayColor).getValColor();

		Ctrl->setGrayed(true);
		Ctrl->setSheetColor(color);

		color = CWidgetManager::getInstance()->getSystemOption(CWidgetManager::OptionCtrlTextGrayColor).getValColor();
		Text->setColor(color);
	}
	else
	{
		// The mission can be taken : COLOR WHITE
		Ctrl->setGrayed(false);
		Ctrl->setSheetColor(CRGBA::White);

		Text->setColor(CRGBA::White);
	}

	// Classic+: type and rewards under the title. A mission that can not be taken gets the color of its title.
	if (Sub)
	{
		const bool normal = (CachePreReqState != MISSION_DESC::PreReqFail && CachePreReqState != MISSION_DESC::PreReqFailAlreadyDone && CachePreReqState != MISSION_DESC::PreReqFailRunning);
		const string typeName = getMissionOfferTypeName(ExtraLeaves[0] ? ExtraLeaves[0]->getValue32() : 0);
		CMissionRewardDisplay display;
		if (Ctrl->getRootBranch())
			getMissionRewardDisplay(Ctrl->getRootBranch()->getFullName() + ":REWARDS", display);
		string rewards = display.Text;
		const string items = display.getItemsSummary();
		if (!items.empty())
			rewards += (rewards.empty() ? "" : ", ") + items;
		string line;
		if (!typeName.empty())
			line = (normal ? "@{FA5F}" : "") + typeName + (normal ? "@{CCCF}" : "") + (rewards.empty() ? "" : ": ");
		line += rewards;
		HasSub = !line.empty();
		if (HasSub)
		{
			Sub->setSingleLineTextFormatTaged(line);
			Sub->setColor(normal ? CRGBA(200, 200, 200, 255) : Text->getColor());
		}
	}
}

// **********************************************************************************
void CDBGroupListSheetMission::CSheetChildMission::updateLayout(CDBGroupListSheetText *pFather)
{
	if (!Sub) return;
	Sub->setActive(HasSub);
	if (!HasSub) return;
	// at the bottom of the row, under the (at most two lines) title
	Sub->setX(pFather->getXText() + getDeltaX(pFather));
	Sub->setY(pFather->getYText() - YItem * pFather->getHSlot() - (pFather->getHSlot() - pFather->getHSpace() - 15));
	Sub->setLineMaxW(pFather->getListGroup()->getWReal() - (pFather->getXText() + getDeltaX(pFather)), false);
}

// **********************************************************************************
void CDBGroupListSheetMission::CSheetChildMission::hide(CDBGroupListSheetText *pFather)
{
	CSheetChild::hide(pFather);
	if (Sub) Sub->setActive(false);
}

// **********************************************************************************
bool CDBGroupListSheetMission::CSheetChildMission::isSheetValid(CDBGroupListSheetText * /* pFather */)
{
	if (!Ctrl) return false;
	return Ctrl->getSheetId() != 0;
}

