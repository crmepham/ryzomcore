// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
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



#ifndef CL_DBGROUP_LIST_SHEET_MISSION_H
#define CL_DBGROUP_LIST_SHEET_MISSION_H


#include "nel/misc/types_nl.h"
#include "dbgroup_list_sheet_text.h"
#include "obs_huge_list.h"

// ***************************************************************************
/**
 * List of mission with a description. Selectable by line.
 * \author Nicolas Vizerie
 * \author Nevrax France
 * \date 2003
 */
class CDBGroupListSheetMission : public CDBGroupListSheetText
{
public:
	// A child node
	struct	CSheetChildMission : public CDBGroupListSheetText::CSheetChild
	{
		//virtual void updateText(CDBGroupListSheetText * /* pFather */, std::string &/* text */) {}
		virtual CViewText *createViewText() const NL_OVERRIDE;
		virtual void updateViewText(CDBGroupListSheetText *pFather) NL_OVERRIDE;
		virtual bool isInvalidated(CDBGroupListSheetText *pFather) NL_OVERRIDE;
		// the sheet is valid if its text is not NULL
		virtual bool isSheetValid(CDBGroupListSheetText *pFather) NL_OVERRIDE;
		virtual void update(CDBGroupListSheetText *pFather) NL_OVERRIDE;
		virtual void init(CDBGroupListSheetText *pFather, uint index) NL_OVERRIDE;
		virtual void updateLayout(CDBGroupListSheetText *pFather) NL_OVERRIDE;
		virtual void hide(CDBGroupListSheetText *pFather) NL_OVERRIDE;

		CSheetChildMission() : CachePreReqState(0), Sub(nullptr), CacheSignature(0), HasSub(false) {}

		CInterfaceProperty	CurrentPreReqState;
		uint8				CachePreReqState;

		// Classic+: second line under the title, "Hunt: 516 dappers, +1 Zorai fame" (type and rewards of the mission)
		CViewText			*Sub;
		// the leaves of the type and rewards of the mission (CHugeListObs::getMissionExtraLeafName), null if none
		NLMISC::CCDBNodeLeaf *ExtraLeaves[CHugeListObs::NbMissionExtra];
		// hash of the values of those leaves when Sub was built
		uint32				CacheSignature;
		bool				HasSub;

		uint32				computeSignature() const;
	};

	CDBGroupListSheetMission (const TCtorParam &param)
		: CDBGroupListSheetText(param)
	{}

	virtual CSheetChild *createSheetChild() NL_OVERRIDE { return new CSheetChildMission; }
};



#endif
