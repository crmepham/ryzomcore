// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010-2018  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2013  Laszlo KIS-ADAM (dfighter) <dfighter1985@gmail.com>
// Copyright (C) 2015-2020  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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



// ----------------------------------------------------------------------------
#include "stdpch.h"

#include "interface_3d_scene.h"
#include "interface_manager.h"
#include "character_3d.h"
#include "../time_client.h"
#include "../entities.h"
#include "../sheet_manager.h"
#include "../color_slot_manager.h"
#include "../entity_animation_manager.h"
#include "../global.h"
#include "../animation_set.h"
#include "../animation_state.h"
#include "../animation_type.h"
#include "../client_cfg.h"
#include "../misc.h"
#include "../weather.h"
#include "../client_sheets/character_sheet.h"
#include "../client_sheets/item_sheet.h"

#include "nel/3d/u_point_light.h"
#include "nel/3d/u_particle_system_instance.h"
#include "nel/3d/u_animation_set.h"
#include "nel/3d/u_play_list.h"
#include "nel/3d/u_play_list_manager.h"
#include "nel/3d/u_scene.h"

#include "nel/misc/xml_auto_ptr.h"
#include "nel/gui/action_handler.h"

#include "nel/gui/lua_ihm.h"

// ----------------------------------------------------------------------------
using namespace std;
using namespace NL3D;
using namespace NLMISC;

// Classic+: animation cycle of the creature preview
static const double CREATURE_IDLE_TIME = 5.0;	// s of idle (rounded up to whole idle cycles) between two other animations
static const double CREATURE_ANIM_FADE = 0.25;	// s of crossfade between two animations

// ----------------------------------------------------------------------------
// CInterface3DScene
// ----------------------------------------------------------------------------
CInterface3DScene::CInterface3DScene(const TCtorParam &param)
: CInterfaceGroup(param)
{
	_Scene = nullptr;
	_AutoAnimSet = nullptr;
	_CurrentCS = 0;
	_CurrentCamera = 0;
	_MouseLDown = false;
	_MouseRDown = false;
	_UserInteraction = false;
	_RotYFactor = _RotZFactor = 0.005f;
	_RotYLimitMin = _RotZLimitMin = -(float)(180.0f / NLMISC::Pi);
	_RotYLimitMax = _RotZLimitMax = (float)(180.0f / NLMISC::Pi);
	_DistLimitMin = 0.1f;
	_DistLimitMax = 15.0f;
	_DistFactor = 0.005f;
}

// ----------------------------------------------------------------------------
CInterface3DScene::~CInterface3DScene()
{
	uint i;

	for (i = 0; i < _Characters.size(); ++i)
		delete _Characters[i];
	for (i = 0; i < _IGs.size(); ++i)
		delete _IGs[i];
	for (i = 0; i < _Cameras.size(); ++i)
		delete _Cameras[i];
	for (i = 0; i < _Lights.size(); ++i)
		delete _Lights[i];
	for (i = 0; i < _Shapes.size(); ++i)
		delete _Shapes[i];
	for (i = 0; i < _Creatures.size(); ++i)
		delete _Creatures[i];
	for (i = 0; i < _FXs.size(); ++i)
		delete _FXs[i];

	NL3D::UDriver *Driver = CViewRenderer::getInstance()->getDriver();
	if (_Scene != nullptr)
		Driver->deleteScene (_Scene);

	if (_AutoAnimSet != nullptr)
		Driver->deleteAnimationSet(_AutoAnimSet);
}

// ----------------------------------------------------------------------------
CInterface3DCharacter	*CInterface3DScene::getCharacter3D(uint index)
{
	nlassert(index < _Characters.size());
	return _Characters[index];
}

// ----------------------------------------------------------------------------
CInterface3DCamera	*CInterface3DScene::getCamera(uint index)
{
	nlassert(index < _Cameras.size());
	return _Cameras[index];
}

// ----------------------------------------------------------------------------
bool CInterface3DScene::parse (xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	if (!CInterfaceElement::parse(cur, parentGroup))
		return false;

	CXMLAutoPtr ptr;
	double value;

	// Check for user interaction properties
	ptr = (char*) xmlGetProp( cur, (xmlChar*)"user_interaction" );
	if (ptr) _UserInteraction = convertBool(ptr);

	ptr = (char*) xmlGetProp( cur, (xmlChar*)"rotz_limit_min" );
	if (ptr)
	{
		fromString((const char*)ptr, value);
		_RotZLimitMin = (float)(value * (NLMISC::Pi/180.0));
	}

	ptr = (char*) xmlGetProp( cur, (xmlChar*)"rotz_limit_max" );
	if (ptr)
	{
		fromString((const char*)ptr, value);
		_RotZLimitMax = (float)(value * (NLMISC::Pi/180.0));
	}

	ptr = (char*) xmlGetProp( cur, (xmlChar*)"rotz_factor" );
	if (ptr) fromString((const char*)ptr, _RotZFactor);

	ptr = (char*) xmlGetProp( cur, (xmlChar*)"roty_limit_min" );
	if (ptr)
	{
		fromString((const char*)ptr, value);
		_RotYLimitMin = (float)(value * (NLMISC::Pi/180.0));
	}

	ptr = (char*) xmlGetProp( cur, (xmlChar*)"roty_limit_max" );
	if (ptr)
	{
		fromString((const char*)ptr, value);
		_RotYLimitMax = (float)(value * (NLMISC::Pi/180.0));
	}

	ptr = (char*) xmlGetProp( cur, (xmlChar*)"roty_factor" );
	if (ptr) fromString((const char*)ptr, _RotYFactor);

	ptr = (char*) xmlGetProp( cur, (xmlChar*)"dist_limit_min" );
	if (ptr) fromString((const char*)ptr, _DistLimitMin);

	ptr = (char*) xmlGetProp( cur, (xmlChar*)"dist_limit_max" );
	if (ptr) fromString((const char*)ptr, _DistLimitMax);

	ptr = (char*) xmlGetProp( cur, (xmlChar*)"dist_factor" );
	if (ptr) fromString((const char*)ptr, _DistFactor);

	// Check right now if this is a reference view
	ptr = (char*) xmlGetProp( cur, (xmlChar*)"reference" );
	_Ref3DScene = nullptr;
	if (ptr)
	{
		CInterfaceElement *pIE = CWidgetManager::getInstance()->getElementFromId(this->getId(), ptr.str());
		_Ref3DScene = dynamic_cast<CInterface3DScene*>(pIE);
	}
	if (_Ref3DScene != nullptr)
	{
		ptr = (char*) xmlGetProp( cur, (xmlChar*)"curcam" );
		if (ptr) setCurrentCamera (ptr.str());
		return true;
	}

	NL3D::UDriver *Driver = CViewRenderer::getInstance()->getDriver();
	nlassert ( Driver != NULL);

	_Scene = Driver->createScene(true);

	_Scene->enableLightingSystem(true);

	CRGBA rgbaTmp;
	ptr = (char*) xmlGetProp( cur, (xmlChar*)"ambient" );
	rgbaTmp = CRGBA::Black;
	if (ptr) rgbaTmp = convertColor(ptr);
	_Scene->setAmbientGlobal(rgbaTmp);

	ptr = (char*) xmlGetProp( cur, (xmlChar*)"sun_ambient" );
	rgbaTmp = CRGBA(50,50,50);
	if (ptr) rgbaTmp = convertColor(ptr);
	_Scene->setSunAmbient(rgbaTmp);

	ptr = (char*) xmlGetProp( cur, (xmlChar*)"sun_diffuse" );
	rgbaTmp = CRGBA::White;
	if (ptr) rgbaTmp = convertColor(ptr);
	_Scene->setSunDiffuse(rgbaTmp);

	ptr = (char*) xmlGetProp( cur, (xmlChar*)"sun_specular" );
	rgbaTmp = CRGBA::White;
	if (ptr) rgbaTmp = convertColor(ptr);
	_Scene->setSunSpecular(rgbaTmp);

	CVector v(-1,1,-1);
	ptr = (char*) xmlGetProp( cur, (xmlChar*)"sun_direction" );
	if (ptr) v = convertVector(ptr);
	_Scene->setSunDirection(v);

	// Read all children
//	bool ok = true;
	cur = cur->children;
	while (cur)
	{
		// Check that this is a camera node
		if ( stricmp((char*)cur->name,"character3d") == 0 )
		{
			CInterface3DCharacter *pCha = new CInterface3DCharacter;
			if (!pCha->parse(cur,this))
			{
				delete pCha;
				nlwarning("character3d not added to scene3d");
			}
			else
			{
				_Characters.push_back(pCha);
			}
		}
		else if ( stricmp((char*)cur->name,"ig") == 0 )
		{
			CInterface3DIG *pIG = new CInterface3DIG;
			if (!pIG->parse(cur,this))
			{
				delete pIG;
				nlwarning("ig not added to scene3d");
			}
			else
			{
				_IGs.push_back(pIG);
			}
		}
		else if ( stricmp((char*)cur->name,"shape") == 0 )
		{
			CInterface3DShape *pShp = new CInterface3DShape;
			if (!pShp->parse(cur,this))
			{
				delete pShp;
				nlwarning("shape not added to scene3d");
			}
			else
			{
				_Shapes.push_back(pShp);
			}
		}
		else if ( stricmp((char*)cur->name,"creature") == 0 )
		{
			CInterface3DCreature *pCre = new CInterface3DCreature;
			if (!pCre->parse(cur,this))
			{
				delete pCre;
				nlwarning("creature not added to scene3d");
			}
			else
			{
				_Creatures.push_back(pCre);
			}
		}
		else if ( stricmp((char*)cur->name,"camera") == 0 )
		{
			CInterface3DCamera *pCam = new CInterface3DCamera;
			if (!pCam->parse(cur,this))
			{
				delete pCam;
				nlwarning("camera not added to scene3d");
			}
			else
			{
				_Cameras.push_back(pCam);
			}
		}
		else if ( stricmp((char*)cur->name,"light") == 0 )
		{
			CInterface3DLight *pLig = new CInterface3DLight;
			if (!pLig->parse(cur,this))
			{
				delete pLig;
				nlwarning("light not added to scene3d");
			}
			else
			{
				_Lights.push_back(pLig);
			}
		}
		else if ( stricmp((char*)cur->name,"fx") == 0 )
		{
			CInterface3DFX *pFX = new CInterface3DFX;
			if (!pFX->parse(cur,this))
			{
				delete pFX;
				nlwarning("fx not added to scene3d");
			}
			else
			{
				_FXs.push_back(pFX);
			}
		}
		else if ( stricmp((char*)cur->name,"auto_anim") == 0 )
		{
			CXMLAutoPtr ptr((const char*)xmlGetProp (cur, (xmlChar*)"name"));
			string animName;
			if (ptr)
				animName = toLowerAscii(CFile::getFilenameWithoutExtension(ptr.str()));

			if (!animName.empty())
			{
				if (_AutoAnimSet == nullptr)
					_AutoAnimSet = CViewRenderer::getInstance()->getDriver()->createAnimationSet();
				uint id = _AutoAnimSet->addAnimation (ptr, animName.c_str ());
				if (id == UAnimationSet::NotFound)
				{
					nlwarning ("Can't load automatic animation '%s'", animName.c_str());
				}
			}
			else
			{
				nlwarning ("Can't get automatic animation name");
			}
		}

		cur = cur->next;
	}

	// if some auto_anim, found, compile and set auto_anim
	if (_AutoAnimSet != nullptr)
	{
		_AutoAnimSet->build ();
		_Scene->setAutomaticAnimationSet (_AutoAnimSet);
	}

	// If no camera create the default one
	if (_Cameras.empty())
	{
		CInterface3DCamera *pCam = new CInterface3DCamera;
		_Cameras.push_back(pCam);
	}

	_CurrentCamera = 0;

	// Initialize all camera distance
	for (uint i = 0; i < _Cameras.size(); ++i)
	{
		CInterface3DCamera *pCam = _Cameras[i];
		pCam->setDist ((pCam->getPos() - pCam->getTarget()).norm());
	}

	// Get the current camera
	ptr = (char*) xmlGetProp( cur, (xmlChar*)"curcam" );
	if (ptr) setCurrentCamera(ptr.str());

	return true;
}

// ----------------------------------------------------------------------------
void CInterface3DScene::checkCoords()
{
	uint i;

	for (i = 0; i < _Characters.size(); ++i)
	{
		_Characters[i]->checkCoords();
	}
	for (i = 0; i < _IGs.size(); ++i)
		_IGs[i]->checkCoords();
	for (i = 0; i < _Creatures.size(); ++i)
		_Creatures[i]->checkCoords();
	for (i = 0; i < _Cameras.size(); ++i)
		_Cameras[i]->checkCoords();
	for (i = 0; i < _Lights.size(); ++i)
		_Lights[i]->checkCoords();
	for (i = 0; i < _FXs.size(); ++i)
		_FXs[i]->checkCoords();

	if (_Scene != nullptr)
		_Scene->animate (TimeInSec-FirstTimeInSec);
}

// ----------------------------------------------------------------------------
void CInterface3DScene::updateCoords ()
{
	CViewBase::updateCoords();
}

// ----------------------------------------------------------------------------
void CInterface3DScene::draw ()
{
	H_AUTO( RZ_Interface_CInterface3DScene_draw  )

	NL3D::UDriver *Driver = CViewRenderer::getInstance()->getDriver();

	if ( Driver == nullptr)
		return;

	// No Op if screen minimized
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CViewRenderer &rVR = *CViewRenderer::getInstance();
	if(rVR.isMinimized())
		return;

	CInterface3DScene *pDisp = this;
	// If this is a reference view
	if (_Ref3DScene != nullptr)
	{
		pDisp = _Ref3DScene;
		pDisp->setFlareContext(1);
	}
	else
	{
		pDisp->setFlareContext(0);
	}

	// This is not a reference view !
	if (pDisp->_Scene == nullptr)
		return;

	CInterface3DCamera *pI3DCam = pDisp->_Cameras[_CurrentCamera];

	// TEMP TEMP TEMP DISPLAY BACKGROUND
	//rVR.drawRotFlipBitmap (_RenderLayer, _XReal, _YReal, _WReal, _HReal, 0, false,
	//						rVR.getBlankTextureId(), CRGBA(255,255,255,255) );
	// TEMP TEMP TEMP

	rVR.flush();

	// Viewport and frustrum
	uint32 wsw, wsh;

	sint32 oldSciX, oldSciY, oldSciW, oldSciH;
	makeNewClip (oldSciX, oldSciY, oldSciW, oldSciH);

	// Display sons only if not total clipped
	if( rVR.isClipWindowEmpty() )
	{
		restoreClip (oldSciX, oldSciY, oldSciW, oldSciH);
		return;
	}

	sint32 clipx,clipy,clipw,cliph;
	getClip (clipx, clipy, clipw, cliph);

	rVR.getScreenSize (wsw, wsh);
	NL3D::CViewport oldVP = Driver->getViewport();
	NL3D::CViewport newVP;
	float vpX = (float) (clipx) / iavoid0(wsw);
	float vpY = (float) (clipy) / iavoid0(wsh);
	float vpW = (float) clipw / iavoid0(wsw);
	float vpH = (float) cliph / iavoid0(wsh);
	newVP.init(vpX, vpY, vpW, vpH);
	NL3D::CFrustum  oldFrustum = CViewRenderer::getInstance()->getDriver()->getFrustum();
	NL3D::CFrustum  newFrustum;
	// Classic+: the far plane follows the distance of the camera (a big shape seen from far away, e.g. a building in the
	// dev builder's object preview, was clipped at 100 m)
	const float farPlane = std::max(100.f, (pI3DCam->getPos() - pI3DCam->getTarget()).norm() * 2.f);
	newFrustum.initPerspective (pI3DCam->getFOV() * (float) (NLMISC::Pi / 180), (float) _WReal / iavoid0(_HReal), 0.1f, farPlane);

	// Ajust frustum when there's clamping on border of screen
	float xLeft		= 0.f;
	float xRight	= 1.f;
	float yBottom	= 0.f;
	float yTop		= 1.f;

	// We assume that the viewport has dimensions < to those of the screen
	if ((_XReal+_WReal) > (clipx+clipw)) // right clamp ?
	{
		xRight = ((clipx+clipw) - _XReal) / (float) _WReal;
	}
	else if (_XReal < clipx) // left clamp
	{
		xLeft = (clipx - _XReal) / (float) _WReal;
	}
	if ((_YReal + _HReal) > (clipy+cliph)) // top clamp ?
	{
		yTop = ((clipy+cliph) - _YReal) / (float) _HReal;
	}
	else if (_YReal < clipy) // bottom clamp
	{
		yBottom = (clipy - _YReal) / (float) _HReal;
	}

	// adjust frustum
	float fWidth = newFrustum.Right - newFrustum.Left;
	float fLeft  = newFrustum.Left;
	newFrustum.Left = fLeft + fWidth * xLeft;
	newFrustum.Right = fLeft + fWidth * xRight;
	float fHeight = newFrustum.Top - newFrustum.Bottom;
	float fBottom = newFrustum.Bottom;
	newFrustum.Bottom = fBottom + fHeight * yBottom;
	newFrustum.Top    = fBottom + fHeight * yTop;

	pDisp->_Scene->setViewport(newVP);
	NL3D::UCamera cam = pDisp->_Scene->getCam();
	cam.setFrustum(newFrustum);

	// Rotate the camera position around the target with the rot parameters
	CVector pos = pI3DCam->getPos() - pI3DCam->getTarget();
//	float dist = pos.norm();
	pos.normalize();
	CMatrix m;
	m.identity();
	m.rotateZ(pI3DCam->getRotZ());
	m.rotateX(pI3DCam->getRotY());
	pos = m.mulVector(pos);
	pos = pos * pI3DCam->getDist();
	pos = pos + pI3DCam->getTarget();
	cam.lookAt (pos, pI3DCam->getTarget(), pI3DCam->getRoll() * (float) (NLMISC::Pi / 180));

	uint i;
	if (!_IGs.empty())
	{
		for (i = 0; i < _Characters.size(); ++i)
			_Characters[i]->setClusterSystem (_IGs[_CurrentCS]->getIG());
		for (i = 0; i < _Shapes.size(); ++i)
			_Shapes[i]->getShape().setClusterSystem (_IGs[_CurrentCS]->getIG());
		for (i = 0; i < _Creatures.size(); ++i)
			_Creatures[i]->setClusterSystem (_IGs[_CurrentCS]->getIG());
		for (i = 0; i < _FXs.size(); ++i)
			if (!_FXs[i]->getPS().empty())
				_FXs[i]->getPS().setClusterSystem (_IGs[_CurrentCS]->getIG());
		cam.setClusterSystem (_IGs[_CurrentCS]->getIG());
	}
	else
	{
		for (i = 0; i < _Characters.size(); ++i)
			_Characters[i]->setClusterSystem ((UInstanceGroup*)-1);
		for (i = 0; i < _Creatures.size(); ++i)
			_Creatures[i]->setClusterSystem ((UInstanceGroup*)-1);
		for (i = 0; i < _Shapes.size(); ++i)
		{
			if (!_Shapes[i]->getShape().empty())
				_Shapes[i]->getShape().setClusterSystem ((UInstanceGroup*)-1);
		}
		for (i = 0; i < _FXs.size(); ++i)
			if (!_FXs[i]->getPS().empty())
				_FXs[i]->getPS().setClusterSystem ((UInstanceGroup*)-1);
		cam.setClusterSystem ((UInstanceGroup*)-1);
	}

	////////////////////////
	// Clear the Z-Buffer //
	////////////////////////
		NL3D::CScissor oldScissor = Driver->getScissor();
		NL3D::CScissor newScissor;
		newScissor.X = vpX;
		newScissor.Y = vpY;
		newScissor.Width = vpW;
		newScissor.Height = vpH;
		Driver->setScissor(newScissor);
		Driver->clearZBuffer();
		Driver->setScissor(oldScissor);
	///////////////////////////////////////////////

	pDisp->_Scene->render();

	Driver->setViewport(oldVP);
	Driver->setFrustum(oldFrustum);

	// Restore render states
	CViewRenderer::getInstance()->setRenderStates();

	restoreClip (oldSciX, oldSciY, oldSciW, oldSciH);
}

// ----------------------------------------------------------------------------
bool CInterface3DScene::handleEvent (const NLGUI::CEventDescriptor &event)
{
	if (!_UserInteraction)
		return false;

	if (!_Active)
		return false;
	// if focus is lost then cancel rotation / zoom
	if (event.getType() == NLGUI::CEventDescriptor::system)
	{
		const NLGUI::CEventDescriptorSystem &eds = (const NLGUI::CEventDescriptorSystem &) event;
		if (eds.getEventTypeExtended() == NLGUI::CEventDescriptorSystem::setfocus)
		{
			const NLGUI::CEventDescriptorSetFocus &edsf = (const NLGUI::CEventDescriptorSetFocus &) eds;
			if (edsf.hasFocus() == false)
			{
				_MouseLDown = false;
				_MouseRDown = false;
				return true;
			}
		}
	}
	if (event.getType() == NLGUI::CEventDescriptor::mouse)
	{
		const NLGUI::CEventDescriptorMouse &eventDesc = (const NLGUI::CEventDescriptorMouse &)event;
		if ((CWidgetManager::getInstance()->getCapturePointerLeft() != this) &&
			(CWidgetManager::getInstance()->getCapturePointerRight() != this) &&
			(!((eventDesc.getX() >= _XReal) &&
			(eventDesc.getX() < (_XReal + _WReal))&&
			(eventDesc.getY() > _YReal) &&
			(eventDesc.getY() <= (_YReal+ _HReal)))))
			return false;

		if (eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mouseleftdown)
		{
			_MouseLDown = true;
			_MouseLDownX = eventDesc.getX();
			_MouseLDownY = eventDesc.getY();
			CInterfaceManager *pIM = CInterfaceManager::getInstance();
			CWidgetManager::getInstance()->setCapturePointerLeft(this); // Because we are not just a control
			return true;
		}
		if (eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mouseleftup)
		{
			_MouseLDown = false;
			return true;
		}
		if (eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mouserightdown)
		{
			_MouseRDown = true;
			_MouseRDownX = eventDesc.getX();
			_MouseRDownY = eventDesc.getY();
			CInterfaceManager *pIM = CInterfaceManager::getInstance();
			CWidgetManager::getInstance()->setCapturePointerRight(this); // Because we are not just a control
			return true;
		}
		if (eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mouserightup)
		{
			_MouseRDown = false;
			return true;
		}
		if (eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mousemove)
		{
			if (_MouseLDown)
			{
				sint32 dx = eventDesc.getX() - _MouseLDownX;
				sint32 dy = eventDesc.getY() - _MouseLDownY;
				mouseLMove (dx,dy);
				_MouseLDownX = eventDesc.getX();
				_MouseLDownY = eventDesc.getY();
			}
			if (_MouseRDown)
			{
				sint32 dx = eventDesc.getX() - _MouseRDownX;
				sint32 dy = eventDesc.getY() - _MouseRDownY;
				mouseRMove (dx,dy);
				_MouseRDownX = eventDesc.getX();
				_MouseRDownY = eventDesc.getY();
			}
			return true;
		}
	}
	return false;
}

// ----------------------------------------------------------------------------
void CInterface3DScene::mouseLMove (sint32 dx, sint32 dy)
{
	const CInterface3DScene *pI3DS = (_Ref3DScene != nullptr) ? _Ref3DScene : this;
	CInterface3DCamera *pI3DCam = pI3DS->_Cameras[_CurrentCamera];
	float ang = pI3DCam->getRotY() + ((float)dy)*_RotYFactor;
	clamp (ang, _RotYLimitMin, _RotYLimitMax);
	pI3DCam->setRotY (ang);
	ang = pI3DCam->getRotZ() - ((float)dx)*_RotZFactor;
	clamp (ang ,_RotZLimitMin, _RotZLimitMax);
	pI3DCam->setRotZ (ang);
}

// ----------------------------------------------------------------------------
void CInterface3DScene::mouseRMove (sint32 /* dx */, sint32 dy)
{
	const CInterface3DScene *pI3DS = (_Ref3DScene != nullptr) ? _Ref3DScene : this;
	CInterface3DCamera *pI3DCam = pI3DS->_Cameras[_CurrentCamera];
	float dist = pI3DCam->getDist() - ((float)dy)*_DistFactor;
	clamp (dist, _DistLimitMin, _DistLimitMax);
	pI3DCam->setDist (dist);
}

// ----------------------------------------------------------------------------
CInterfaceElement* CInterface3DScene::getElement (const string &id)
{
	if (id == getId())
		return this;

	string sTmp = id.substr(0, getId().size());
	if (sTmp != getId()) return nullptr;

	uint i;

	for (i = 0; i < _Characters.size(); ++i)
		if (id == _Characters[i]->getId())
			return _Characters[i];

	for (i = 0; i < _IGs.size(); ++i)
		if (id == _IGs[i]->getId())
			return _IGs[i];

	for (i = 0; i < _Shapes.size(); ++i)
		if (id == _Shapes[i]->getId())
			return _Shapes[i];

	for (i = 0; i < _Creatures.size(); ++i)
		if (id == _Creatures[i]->getId())
			return _Creatures[i];

	for (i = 0; i < _Cameras.size(); ++i)
		if (id == _Cameras[i]->getId())
			return _Cameras[i];

	for (i = 0; i < _Lights.size(); ++i)
		if (id == _Lights[i]->getId())
			return _Lights[i];

	for (i = 0; i < _FXs.size(); ++i)
		if (id == _FXs[i]->getId())
			return _FXs[i];

	return nullptr;
}
	
// ----------------------------------------------------------------------------
string CInterface3DScene::getCurrentCamera() const
{
	const CInterface3DScene *pI3DS = (_Ref3DScene != nullptr) ? _Ref3DScene : this;
	string name = pI3DS->_Cameras[_CurrentCamera]->getId();
	name = name.substr(name.rfind(':'));
	return name;
}

// ----------------------------------------------------------------------------
void CInterface3DScene::setCurrentCamera (const string &name)
{
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CInterface3DScene *pI3DS = (_Ref3DScene != nullptr) ? _Ref3DScene : this;
	CInterfaceElement *pIE = CWidgetManager::getInstance()->getElementFromId(pI3DS->getId(), name);
	CInterface3DCamera *pI3DCam = dynamic_cast<CInterface3DCamera*>(pIE);
	if (pI3DCam != nullptr)
	{
		uint i = 0;
		for (i = 0; i < pI3DS->_Cameras.size(); ++i)
			if (pI3DS->_Cameras[i] == pI3DCam)
				break;
		if (i != pI3DS->_Cameras.size())
			_CurrentCamera = i;
	}
}

// ----------------------------------------------------------------------------
string CInterface3DScene::getCurrentClusterSystem () const
{
	const CInterface3DScene *pI3DS = (_Ref3DScene != nullptr) ? _Ref3DScene : this;
	string name = pI3DS->_IGs[_CurrentCS]->getId();
	name = name.substr(name.rfind(':'));
	return name;
}

// ----------------------------------------------------------------------------
void CInterface3DScene::setCurrentClusterSystem(const string &sCSName)
{
	CInterfaceManager *pIM = CInterfaceManager::getInstance();
	CInterface3DScene *pI3DS = (_Ref3DScene != nullptr) ? _Ref3DScene : this;
	CInterfaceElement *pIE = CWidgetManager::getInstance()->getElementFromId(pI3DS->getId(), sCSName);
	CInterface3DIG *pI3DIG = dynamic_cast<CInterface3DIG*>(pIE);
	if (pI3DIG != nullptr)
	{
		uint i = 0;
		for (i = 0; i < pI3DS->_IGs.size(); ++i)
			if (pI3DS->_IGs[i] == pI3DIG)
				break;
		if (i != pI3DS->_IGs.size())
			_CurrentCS = i;
	}
}

// ----------------------------------------------------------------------------
void CInterface3DScene::remove(NL3D::UInstanceGroup *pIG)
{
	uint32 i;
	for (i = 0; i < _Characters.size(); ++i)
		_Characters[i]->setClusterSystem ((UInstanceGroup*)nullptr);
	for (i = 0; i < _Shapes.size(); ++i)
		_Shapes[i]->getShape().setClusterSystem ((UInstanceGroup*)nullptr);
	for (i = 0; i < _FXs.size(); ++i)
		if (!_FXs[i]->getPS().empty())
			_FXs[i]->getPS().setClusterSystem ((UInstanceGroup*)nullptr);

	CInterface3DScene *pDisp = this;
	if (_Ref3DScene != nullptr)
		pDisp = _Ref3DScene;
	if (pDisp->_Scene == nullptr)
		return;
	NL3D::UCamera cam = pDisp->_Scene->getCam();
	cam.setClusterSystem ((UInstanceGroup*)nullptr);

	pIG->removeFromScene(*_Scene);
	_Scene->deleteInstanceGroup(pIG);
}

// ----------------------------------------------------------------------------
// CInterface3DCharacter
// ----------------------------------------------------------------------------

// ----------------------------------------------------------------------------
CInterface3DCharacter::CInterface3DCharacter()
{
	_Char3D = nullptr;
}

// ----------------------------------------------------------------------------
CInterface3DCharacter::~CInterface3DCharacter()
{
	delete _Char3D;
}

// ----------------------------------------------------------------------------
bool CInterface3DCharacter::parse (xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	if (!CInterfaceElement::parse(cur, parentGroup))
		return false;

	CXMLAutoPtr ptr((const char*)xmlGetProp (cur, (xmlChar*)"dblink"));
	_DBLink.clear();
	if (ptr) _DBLink = (const char *)ptr;

	CVector pos(0,0,0), rot(0,0,0);
	ptr = xmlGetProp (cur, (xmlChar*)"pos");
	if (ptr) pos = convertVector(ptr);

	ptr = xmlGetProp (cur, (xmlChar*)"rot");
	if (ptr) rot = convertVector(ptr);

	bool copyAnim = false;
	ptr = xmlGetProp (cur, (xmlChar*)"copy_anim");
	if (ptr) copyAnim = convertBool(ptr);

	_Char3D = new CCharacter3D;
	_Char3D->copyAnimation(copyAnim);
	_Char3D->init (dynamic_cast<CInterface3DScene*>(parentGroup)->getScene());
	_Char3D->setPos (pos.x, pos.y, pos.z);
	_Char3D->setRotEuler (	rot.x * ((float)(NLMISC::Pi / 180)),
							rot.y * ((float)(NLMISC::Pi / 180)),
							rot.z * ((float)(NLMISC::Pi / 180))	);
	checkCoords();

	return true;
}

// ----------------------------------------------------------------------------
void CInterface3DCharacter::checkCoords()
{
	if (_Char3D)
	{
		SCharacter3DSetup c3Ds = _Char3D->getCurrentSetup();
		if ((_DBLink.empty()) || (_DBLink == "player"))
			c3Ds.setupFromSERVERDataBase();
		else if (_DBLink == "target")
		{
			if (UserEntity != nullptr)
			{
				CEntityCL *selection = EntitiesMngr.entity(UserEntity->selection());
				if (selection != nullptr)
					c3Ds.setupFromSERVERDataBase(selection->slot());
			}
		}
		else
			c3Ds.setupFromDataBase (_DBLink);
		_Char3D->setup (c3Ds);
		_Char3D->animate (TimeInSec);
	}
}

// ----------------------------------------------------------------------------
void CInterface3DCharacter::setupCharacter3D(sint32 slot)
{
	SCharacter3DSetup c3Ds = _Char3D->getCurrentSetup();
	c3Ds.setupFromSERVERDataBase((uint8)slot);
	_Char3D->setup(c3Ds);
}

// ----------------------------------------------------------------------------
int CInterface3DCharacter::luaSetupCharacter3D(CLuaState &ls)
{
	const char *funcName = "setupCharacter3D";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TNUMBER);
	setupCharacter3D((sint32) ls.toInteger(1));
	return 0;
}

// ----------------------------------------------------------------------------
int CInterface3DCharacter::luaEnableLOD(CLuaState &ls)
{
	const char *funcName = "enableLOD";
	CLuaIHM::checkArgCount(ls, funcName, 1);
	CLuaIHM::checkArgType(ls, funcName, 1, LUA_TBOOLEAN);
	if (!_Char3D->getSkeleton().empty())
	{
		_Char3D->getSkeleton().enableLOD(ls.toBoolean(1));
	}
	return 0;
}

// ----------------------------------------------------------------------------
void CInterface3DCharacter::setClusterSystem (UInstanceGroup *pIG)
{
	if (_Char3D != nullptr)
		_Char3D->setClusterSystem (pIG);
}

// ----------------------------------------------------------------------------
float CInterface3DCharacter::getPosX () const
{
	if (_Char3D == nullptr) return 0.0;
	float x, y ,z;
	_Char3D->getPos (x, y, z);
	return x;
}

// ----------------------------------------------------------------------------
float CInterface3DCharacter::getPosY () const
{
	if (_Char3D == nullptr) return 0.0;
	float x, y ,z;
	_Char3D->getPos (x, y, z);
	return y;
}

// ----------------------------------------------------------------------------
float CInterface3DCharacter::getPosZ () const
{
	if (_Char3D == nullptr) return 0.0;
	float x, y ,z;
	_Char3D->getPos (x, y, z);
	return z;
}

// ----------------------------------------------------------------------------
void CInterface3DCharacter::setPosX (float f)
{
	if (_Char3D == nullptr) return;
	float x, y ,z;
	_Char3D->getPos(x, y, z);
	x = f;
	_Char3D->setPos(x, y, z);
}

// ----------------------------------------------------------------------------
void CInterface3DCharacter::setPosY (float f)
{
	if (_Char3D == nullptr) return;
	float x, y ,z;
	_Char3D->getPos(x, y, z);
	y = f;
	_Char3D->setPos(x, y, z);
}

// ----------------------------------------------------------------------------
void CInterface3DCharacter::setPosZ (float f)
{
	if (_Char3D == nullptr) return;
	float x, y ,z;
	_Char3D->getPos(x, y, z);
	z = f;
	_Char3D->setPos(x, y, z);
}

// ----------------------------------------------------------------------------
float CInterface3DCharacter::getRotX () const
{
	if (_Char3D == nullptr) return 0.0;
	float x, y ,z;
	_Char3D->getRotEuler(x, y, z);
	return x / ((float)(NLMISC::Pi / 180));
}

// ----------------------------------------------------------------------------
float CInterface3DCharacter::getRotY () const
{
	if (_Char3D == nullptr) return 0.0;
	float x, y ,z;
	_Char3D->getRotEuler(x, y, z);
	return y / ((float)(NLMISC::Pi / 180));
}

// ----------------------------------------------------------------------------
float CInterface3DCharacter::getRotZ () const
{
	if (_Char3D == nullptr) return 0.0;
	float x, y ,z;
	_Char3D->getRotEuler(x, y, z);
	return z / ((float)(NLMISC::Pi / 180));
}

// ----------------------------------------------------------------------------
void CInterface3DCharacter::setRotX (float f)
{
	if (_Char3D == nullptr) return;
	float x, y ,z;
	_Char3D->getRotEuler(x, y, z);
	x = f * ((float)(NLMISC::Pi / 180));
	_Char3D->setRotEuler(x, y, z);
}

// ----------------------------------------------------------------------------
void CInterface3DCharacter::setRotY (float f)
{
	if (_Char3D == nullptr) return;
	float x, y ,z;
	_Char3D->getRotEuler(x, y, z);
	y = f * ((float)(NLMISC::Pi / 180));
	_Char3D->setRotEuler(x, y, z);
}

// ----------------------------------------------------------------------------
void CInterface3DCharacter::setRotZ (float f)
{
	if (_Char3D == nullptr) return;
	float x, y ,z;
	_Char3D->getRotEuler(x, y, z);
	z = f * ((float)(NLMISC::Pi / 180));
	_Char3D->setRotEuler(x, y, z);
}

// ----------------------------------------------------------------------------
float CInterface3DCharacter::getHeadX () const
{
	if (_Char3D == nullptr) return 0.0;
	float x, y ,z;
	_Char3D->getHeadPos (x, y, z);
	return x;
}

// ----------------------------------------------------------------------------
float CInterface3DCharacter::getHeadY () const
{
	if (_Char3D == nullptr) return 0.0;
	float x, y ,z;
	_Char3D->getHeadPos (x, y, z);
	return y;
}

// ----------------------------------------------------------------------------
float CInterface3DCharacter::getHeadZ () const
{
	if (_Char3D == nullptr) return 0.0;
	float x, y ,z;
	_Char3D->getHeadPos (x, y, z);
	return z;
}

// ----------------------------------------------------------------------------
void CInterface3DCharacter::setAnim (sint32 anim)
{
	if (_Char3D)
		_Char3D->setAnim(anim);

	checkCoords();
}

// ----------------------------------------------------------------------------
void CInterface3DCharacter::setPeople(const std::string & people)
{
	_Char3D->setPeople(EGSPD::CPeople::fromString(people));
}

// ----------------------------------------------------------------------------
std::string	CInterface3DCharacter::getPeople() const
{
	return EGSPD::CPeople::toString(_Char3D->getPeople());
}

// ----------------------------------------------------------------------------
void CInterface3DCharacter::setSex(bool male)
{
	_Char3D->setSex(male);
}

// ----------------------------------------------------------------------------
bool	CInterface3DCharacter::getSex() const
{
	return _Char3D->getSex();
}


// ----------------------------------------------------------------------------
// CInterface3DIG
// ----------------------------------------------------------------------------

// ----------------------------------------------------------------------------
CInterface3DIG::~CInterface3DIG()
{
	CInterface3DScene *pI3DS = dynamic_cast<CInterface3DScene*>(_Parent);
	nlassert(pI3DS != NULL);
	if (_IG)
	{
		_IG->removeFromScene(*pI3DS->getScene());
		pI3DS->getScene()->deleteInstanceGroup(_IG);
		_IG = nullptr;
	}
}

// ----------------------------------------------------------------------------
bool CInterface3DIG::parse (xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	if (!CInterfaceElement::parse(cur, parentGroup))
		return false;

	CXMLAutoPtr ptr((const char*)xmlGetProp (cur, (xmlChar*)"pos"));
	if (ptr) _Pos = convertVector(ptr);

	ptr = xmlGetProp (cur, (xmlChar*)"rot");
	if (ptr) _Rot = convertVector(ptr);

	ptr = xmlGetProp (cur, (xmlChar*)"name");
	if (ptr) _Name = toLowerAscii((const char*)ptr);

	_IG = UInstanceGroup::createInstanceGroup(_Name);
	if (_IG == nullptr)
		return true; // Create anyway
	_IG->setPos (_Pos);
	//_IG->setRot (_Rot);
	setRotX (_Rot.x);
	setRotY (_Rot.y);
	setRotZ (_Rot.z);
	_IG->addToScene (*dynamic_cast<CInterface3DScene*>(parentGroup)->getScene(), CViewRenderer::getInstance()->getDriver() );
	dynamic_cast<CInterface3DScene*>(parentGroup)->getScene()->setToGlobalInstanceGroup (_IG);

	return true;
}

// ----------------------------------------------------------------------------
float CInterface3DIG::getPosX () const
{
	return _Pos.x;
}

// ----------------------------------------------------------------------------
float CInterface3DIG::getPosY () const
{
	return _Pos.y;
}

// ----------------------------------------------------------------------------
float CInterface3DIG::getPosZ () const
{
	return _Pos.z;
}

// ----------------------------------------------------------------------------
void CInterface3DIG::setPosX (float f)
{
	_Pos.x = f;
	if (_IG != nullptr) _IG->setPos(_Pos);
}

// ----------------------------------------------------------------------------
void CInterface3DIG::setPosY (float f)
{
	_Pos.y = f;
	if (_IG != nullptr) _IG->setPos(_Pos);
}

// ----------------------------------------------------------------------------
void CInterface3DIG::setPosZ (float f)
{
	_Pos.z = f;
	if (_IG != nullptr) _IG->setPos(_Pos);
}

// ----------------------------------------------------------------------------
float CInterface3DIG::getRotX () const
{
	return _Rot.x;
}

// ----------------------------------------------------------------------------
float CInterface3DIG::getRotY () const
{
	return _Rot.y;
}

// ----------------------------------------------------------------------------
float CInterface3DIG::getRotZ () const
{
	return _Rot.z;
}

// ----------------------------------------------------------------------------
void CInterface3DIG::setRotX (float f)
{
	_Rot.x = f;
	CMatrix m;
	m.identity();
	m.setRot (_Rot,CMatrix::XYZ);
	CQuat q = m.getRot();
	_IG->setRotQuat (q);
}

// ----------------------------------------------------------------------------
void CInterface3DIG::setRotY (float f)
{
	_Rot.y = f;
	CMatrix m;
	m.identity();
	m.setRot (_Rot,CMatrix::XYZ);
	CQuat q = m.getRot();
	_IG->setRotQuat (q);
}

// ----------------------------------------------------------------------------
void CInterface3DIG::setRotZ (float f)
{
	_Rot.z = f;
	CMatrix m;
	m.identity();
	m.setRot (_Rot,CMatrix::XYZ);
	CQuat q = m.getRot();
	_IG->setRotQuat (q);
}

// ----------------------------------------------------------------------------
std::string CInterface3DIG::getName() const
{
	return _Name;
}

// ----------------------------------------------------------------------------
void CInterface3DIG::setName (const std::string &ht)
{
	string lwrname = toLowerAscii(ht);
	if (lwrname != _Name)
	{
		CInterface3DScene *pI3DS = dynamic_cast<CInterface3DScene*>(_Parent);
		nlassert(pI3DS != NULL);

		if (_IG != nullptr)
		{
			pI3DS->remove(_IG);
			_IG = nullptr;
		}

		_Name = lwrname;
		_IG = UInstanceGroup::createInstanceGroup(_Name);
		if (_IG == nullptr) return;
		_IG->setPos (_Pos);
		_IG->addToScene (*pI3DS->getScene(), CViewRenderer::getInstance()->getDriver() );
		pI3DS->getScene()->setToGlobalInstanceGroup (_IG);
	}
}

// ----------------------------------------------------------------------------
// CInterface3DShape
// ----------------------------------------------------------------------------

// ----------------------------------------------------------------------------
CInterface3DShape::~CInterface3DShape()
{
	CInterface3DScene *pI3DS = dynamic_cast<CInterface3DScene*>(_Parent);
	nlassert(pI3DS != NULL);
	if (!_Instance.empty())
		pI3DS->getScene()->deleteInstance(_Instance);
}

// ----------------------------------------------------------------------------
bool CInterface3DShape::parse (xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	nlinfo("SHAPE ID PARENT = %s", parentGroup->getId().c_str());
	if (!CInterfaceElement::parse(cur, parentGroup))
		return false;

	CXMLAutoPtr ptr((const char*)xmlGetProp (cur, (xmlChar*)"pos"));
	if (ptr) _Pos = convertVector(ptr);

	ptr = xmlGetProp (cur, (xmlChar*)"rot");
	if (ptr) _Rot = convertVector(ptr);

	ptr = xmlGetProp (cur, (xmlChar*)"name");
	if (ptr) _Name = toLowerAscii((const char*)ptr);

	_Instance = dynamic_cast<CInterface3DScene*>(parentGroup)->getScene()->createInstance(_Name);
	if (_Instance.empty())
		return false;

	_Instance.setTransformMode(UTransformable::RotEuler);
	_Instance.setPos (_Pos);
	_Instance.setRotEuler (_Rot.x, _Rot.y, _Rot.z);

	return true;
}

// ----------------------------------------------------------------------------
float CInterface3DShape::getPosX () const
{
	return _Pos.x;
}

// ----------------------------------------------------------------------------
float CInterface3DShape::getPosY () const
{
	return _Pos.y;
}

// ----------------------------------------------------------------------------
float CInterface3DShape::getPosZ () const
{
	return _Pos.z;
}

// ----------------------------------------------------------------------------
void CInterface3DShape::setPosX (float f)
{
	_Pos.x = f;
	if (!_Instance.empty()) _Instance.setPos(_Pos);
}

// ----------------------------------------------------------------------------
void CInterface3DShape::setPosY (float f)
{
	_Pos.y = f;
	if (!_Instance.empty()) _Instance.setPos(_Pos);
}

// ----------------------------------------------------------------------------
void CInterface3DShape::setPosZ (float f)
{
	_Pos.z = f;
	if (!_Instance.empty()) _Instance.setPos(_Pos);
}

// ----------------------------------------------------------------------------
float CInterface3DShape::getRotX () const
{
	return _Rot.x / ((float)(NLMISC::Pi / 180));
}

// ----------------------------------------------------------------------------
float CInterface3DShape::getRotY () const
{
	return _Rot.y / ((float)(NLMISC::Pi / 180));
}

// ----------------------------------------------------------------------------
float CInterface3DShape::getRotZ () const
{
	return _Rot.z / ((float)(NLMISC::Pi / 180));
}

// ----------------------------------------------------------------------------
void CInterface3DShape::setRotX (float f)
{
	_Rot.x = f * ((float)(NLMISC::Pi / 180));
	if (!_Instance.empty()) _Instance.setRotEuler (_Rot.x, _Rot.y, _Rot.z);
}

// ----------------------------------------------------------------------------
void CInterface3DShape::setRotY (float f)
{
	_Rot.y = f * ((float)(NLMISC::Pi / 180));
	if (!_Instance.empty()) _Instance.setRotEuler (_Rot.x, _Rot.y, _Rot.z);
}

// ----------------------------------------------------------------------------
void CInterface3DShape::setRotZ (float f)
{
	_Rot.z = f * ((float)(NLMISC::Pi / 180));
	if (!_Instance.empty()) _Instance.setRotEuler (_Rot.x, _Rot.y, _Rot.z);
}

// ----------------------------------------------------------------------------
std::string CInterface3DShape::getName() const
{
	return _Name;
}

// ----------------------------------------------------------------------------
void CInterface3DShape::setName (const std::string &ht)
{
	if (ht.empty())
	{
		CInterface3DScene *pI3DS = dynamic_cast<CInterface3DScene*>(_Parent);
		nlassert(pI3DS != NULL);

		if (!_Instance.empty())
		{
			pI3DS->getScene()->deleteInstance(_Instance);
		}
		_Name.clear();
		return;
	}

	string lwrname = toLowerAscii(ht);
	if (lwrname != _Name)
	{
		CInterface3DScene *pI3DS = dynamic_cast<CInterface3DScene*>(_Parent);
		nlassert(pI3DS != NULL);

		if (!_Instance.empty())
		{
			pI3DS->getScene()->deleteInstance(_Instance);
		}

		_Name = lwrname;
		_Instance = pI3DS->getScene()->createInstance(_Name);
		if (_Instance.empty()) return;
		_Instance.setTransformMode(UTransformable::RotEuler);
		_Instance.setPos (_Pos);
		_Instance.setRotEuler (_Rot.x, _Rot.y, _Rot.z);
	}
}

// ----------------------------------------------------------------------------
static bool getShapeBBox (const NL3D::UInstance &inst, NLMISC::CAABBox &bbox)
{
	if (inst.empty()) return false;
	inst.getShapeAABBox(bbox);
	return true;
}

float CInterface3DShape::getBBoxSize () const
{
	NLMISC::CAABBox b;
	if (!getShapeBBox(_Instance, b)) return 0.f;
	CVector h = b.getHalfSize();
	return 2.f * std::max(h.x, std::max(h.y, h.z));
}

float CInterface3DShape::getBBoxCenterX () const
{
	NLMISC::CAABBox b;
	return getShapeBBox(_Instance, b) ? b.getCenter().x : 0.f;
}

float CInterface3DShape::getBBoxCenterY () const
{
	NLMISC::CAABBox b;
	return getShapeBBox(_Instance, b) ? b.getCenter().y : 0.f;
}

float CInterface3DShape::getBBoxCenterZ () const
{
	NLMISC::CAABBox b;
	return getShapeBBox(_Instance, b) ? b.getCenter().z : 0.f;
}

float CInterface3DShape::getBBoxHalfX () const
{
	NLMISC::CAABBox b;
	return getShapeBBox(_Instance, b) ? b.getHalfSize().x : 0.f;
}

float CInterface3DShape::getBBoxHalfY () const
{
	NLMISC::CAABBox b;
	return getShapeBBox(_Instance, b) ? b.getHalfSize().y : 0.f;
}

float CInterface3DShape::getBBoxHalfZ () const
{
	NLMISC::CAABBox b;
	return getShapeBBox(_Instance, b) ? b.getHalfSize().z : 0.f;
}

// ----------------------------------------------------------------------------
// CInterface3DCreature
// ----------------------------------------------------------------------------

// ----------------------------------------------------------------------------
CInterface3DCreature::CInterface3DCreature()
{
	_Scene = nullptr;
	_Pos = NLMISC::CVector(0,0,0);
	_Rot = NLMISC::CVector(0,0,0);
	_Scale = 1.f;
	_PlayListManager = nullptr;
	_PlayList = nullptr;
	_BBoxVersion = 0;
	_IdleRootXY = CVector::Null;
	_AnimId = ~0u;
	_AnimOrigin = 0.0;
	_BBoxDrawn = false;
	_ClusterSystem = nullptr;
	_CycleIdx = 0;
	_CurSlot = MOVE;
	_AnimIdle = true;
	_Fading = false;
	_FadeStart = 0.0;
	_PrevAnimId = ~0u;
	_PrevOrigin = 0.0;
	_PrevIdle = true;
}

// ----------------------------------------------------------------------------
CInterface3DCreature::~CInterface3DCreature()
{
	// the elements are deleted before the scene (see ~CInterface3DScene), so _Scene is still valid here
	clear();
}

// ----------------------------------------------------------------------------
bool CInterface3DCreature::parse (xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	if (!CInterfaceElement::parse(cur, parentGroup))
		return false;

	CInterface3DScene *pI3DS = dynamic_cast<CInterface3DScene*>(parentGroup);
	if (pI3DS == nullptr || pI3DS->getScene() == nullptr)
		return false;
	_Scene = pI3DS->getScene();

	CXMLAutoPtr ptr((const char*)xmlGetProp (cur, (xmlChar*)"pos"));
	if (ptr) _Pos = convertVector(ptr);

	// like the properties, the rotation of the xml is in degrees
	ptr = xmlGetProp (cur, (xmlChar*)"rot");
	if (ptr)
	{
		_Rot = convertVector(ptr);
		_Rot *= (float)(NLMISC::Pi / 180);
	}

	ptr = xmlGetProp (cur, (xmlChar*)"sheet");
	if (ptr) setSheet((const char*)ptr);

	return true;
}

// ----------------------------------------------------------------------------
void CInterface3DCreature::checkCoords()
{
	updateCycle();
	if (_PlayListManager != nullptr)
		_PlayListManager->animate (TimeInSec);
	if (_AnimId != ~0u)
		applyTransform();

	// once drawn, the bones the skins use give the real box of the creature (posed, scaled), in place of the estimate of build()
	if (!_BBoxDrawn && !_Skeleton.empty())
	{
		CAABBox wb;
		if (_Skeleton.computeRenderedBBoxWithBoneSphere(wb, true))
		{
			// world box back to the creature's own space (the view turns the creature only after it is fitted)
			wb.setCenter(wb.getCenter() - _Pos);
			_BBox = wb;
			_BBoxDrawn = true;
			++_BBoxVersion;
		}
	}
}

// ----------------------------------------------------------------------------
void CInterface3DCreature::setClusterSystem (UInstanceGroup *pIG)
{
	_ClusterSystem = pIG;
	if (!_Skeleton.empty())
		_Skeleton.setClusterSystem(pIG);
	else
	{
		for (uint i = 0; i < _Instances.size(); ++i)
			_Instances[i].setClusterSystem(pIG);
	}
}

// ----------------------------------------------------------------------------
float CInterface3DCreature::getBBoxSize () const
{
	const CVector h = _BBox.getHalfSize();
	return 2.f * std::max(h.x, std::max(h.y, h.z));
}

// ----------------------------------------------------------------------------
void CInterface3DCreature::applyTransform()
{
	if (!_Skeleton.empty())
	{
		// like the entities of the world: a quaternion (some skeletons go wrong in euler mode)
		// The animations of the creatures move and turn the whole skeleton with their root track (the "pos" and "rotquat"
		// channels, disabled in the play list): like the entities of the world (CCharacterCL::updateDisplay), that track is
		// applied here, under the turn of the view. Some skeletons are upright without it (gingo, capryni).
		CMatrix m;
		m.setRot(_Rot, CMatrix::XYZ);
		CQuat animRot = CQuat::Identity;
		CVector animPos = CVector::Null;
		if (_AnimId != ~0u && EAM != nullptr)
		{
			// the root of the animation playing; the horizontal move of the others than idle is replaced by the place
			// of the idle at its start (the creature stays where the view centered it: an attack or a walk would take it
			// out of the view, and dropping it altogether slid the creatures whose idle stands off the origin)
			const CVector idleXY = _IdleRootXY;
			const auto sampleRoot = [idleXY](uint animId, double origin, bool idle, CQuat &rot, CVector &pos)
			{
				const double length = EAM->getAnimationLength(animId);
				const double t = length > 0.0 ? fmod(std::max(0.0, TimeInSec - origin), length) : 0.0;
				if (!EAM->interpolate(animId, t, rot))
					rot = CQuat::Identity;
				if (!EAM->interpolate(animId, t, pos))
					pos = CVector::Null;
				if (!idle)
				{
					pos.x = idleXY.x;
					pos.y = idleXY.y;
				}
			};
			sampleRoot(_AnimId, _AnimOrigin, _AnimIdle, animRot, animPos);
			if (_Fading && _PrevAnimId != ~0u)
			{
				// same weight as the play list slots
				const float w = (float)std::min(1.0, std::max(0.0, (TimeInSec - _FadeStart) / CREATURE_ANIM_FADE));
				CQuat prevRot;
				CVector prevPos;
				sampleRoot(_PrevAnimId, _PrevOrigin, _PrevIdle, prevRot, prevPos);
				animRot = CQuat::slerp(prevRot, animRot, w);
				animPos = prevPos * (1.f - w) + animPos * w;
			}
		}
		CMatrix a;
		a.setRot(animRot);
		const CMatrix full = m * a;
		_Skeleton.setTransformMode(UTransformable::RotQuat);
		_Skeleton.setPos(_Pos + m.mulVector(animPos * _Scale));
		_Skeleton.setRotQuat(full.getRot());
	}
	else if (!_Instances.empty() && !_Instances[0].empty())
	{
		_Instances[0].setTransformMode(UTransformable::RotEuler);
		_Instances[0].setPos(_Pos);
		_Instances[0].setRotEuler(_Rot.x, _Rot.y, _Rot.z);
	}
}

// ----------------------------------------------------------------------------
// plays the step of the cycle from origin on, the one playing (if any) fades out over CREATURE_ANIM_FADE
void CInterface3DCreature::startStep (uint step, double origin)
{
	if (_PlayList == nullptr || step >= _Cycle.size())
		return;
	if (_AnimId != ~0u)
	{
		_Fading = true;
		_FadeStart = origin;
		_PrevAnimId = _AnimId;
		_PrevOrigin = _AnimOrigin;
		_PrevIdle = _AnimIdle;
		_CurSlot = (uint8)(1 - _CurSlot);
	}
	_CycleIdx = step;
	_AnimId = _Cycle[step].AnimId;
	_AnimIdle = _Cycle[step].Idle;
	_AnimOrigin = origin;
	_PlayList->setAnimation(_CurSlot, _AnimId);
	_PlayList->setSpeedFactor(_CurSlot, 1.f);
	_PlayList->setTimeOrigin(_CurSlot, origin);
	_PlayList->setWrapMode(_CurSlot, UPlayList::Repeat);
	_PlayList->setWeight(_CurSlot, _Fading ? 0.f : 1.f);
}

// ----------------------------------------------------------------------------
// moves the cycle on: the animation at the end of its time (a whole idle cycle after CREATURE_IDLE_TIME, one play of
// the others) gives way to the next with a crossfade, which starts before the end so that both are in step
void CInterface3DCreature::updateCycle()
{
	if (_PlayList == nullptr || _AnimId == ~0u)
		return;

	if (_Fading)
	{
		const double w = (TimeInSec - _FadeStart) / CREATURE_ANIM_FADE;
		if (w >= 1.0)
		{
			_Fading = false;
			_PrevAnimId = ~0u;
			_PlayList->setAnimation((uint8)(1 - _CurSlot), UPlayList::empty);
			_PlayList->setWeight(_CurSlot, 1.f);
		}
		else
		{
			const float f = (float)std::max(0.0, w);
			_PlayList->setWeight(_CurSlot, f);
			_PlayList->setWeight((uint8)(1 - _CurSlot), 1.f - f);
		}
	}

	if (_Cycle.size() < 2 || EAM == nullptr || _Fading)
		return;
	const double length = EAM->getAnimationLength(_AnimId);
	if (length <= 0.0)
		return;
	const double duration = _AnimIdle ? std::max(1.0, std::ceil(CREATURE_IDLE_TIME / length)) * length : length;
	const double switchTime = _AnimOrigin + std::max(0.0, duration - CREATURE_ANIM_FADE);
	if (TimeInSec < switchTime)
		return;
	// after a long pause (hidden window) do not replay the lost time
	startStep((_CycleIdx + 1) % (uint)_Cycle.size(), TimeInSec - switchTime > 1.0 ? TimeInSec : switchTime);
}

// ----------------------------------------------------------------------------
void CInterface3DCreature::setSheet (const std::string &sheet)
{
	string lwr = toLowerAscii(sheet);
	if (lwr == _Sheet)
		return;
	_Sheet = lwr;
	clear();
	build();
}

// ----------------------------------------------------------------------------
// deletes the animation, the instances and the skeleton (in the order of CCharacter3D)
void CInterface3DCreature::clear()
{
	_BBox = CAABBox();
	_BBoxDrawn = false;
	++_BBoxVersion;
	_Scale = 1.f;
	if (_Scene == nullptr)
		return;

	if (_PlayListManager != nullptr)
	{
		if (_PlayList != nullptr)
		{
			_PlayList->resetAllChannels();
			_PlayListManager->deletePlayList(_PlayList);
		}
		_Scene->deletePlayListManager(_PlayListManager);
	}
	_PlayList = nullptr;
	_PlayListManager = nullptr;
	_AnimId = ~0u;
	_Cycle.clear();
	_CycleIdx = 0;
	_CurSlot = MOVE;
	_AnimIdle = true;
	_Fading = false;
	_PrevAnimId = ~0u;

	for (uint i = 0; i < _Instances.size(); ++i)
		if (!_Instances[i].empty())
			_Scene->deleteInstance(_Instances[i]);
	_Instances.clear();

	if (!_Skeleton.empty())
		_Scene->deleteSkeleton(_Skeleton);
	_Skeleton = nullptr;
}

// ----------------------------------------------------------------------------
// builds the creature of the sheet like CCharacterCL does: skeleton (scaled by the sheet), the body parts of the sheet
// bound to it, and the idle animation of its animation set repeated. Shows nothing when the sheet is empty or unknown.
void CInterface3DCreature::build()
{
	if (_Scene == nullptr || _Sheet.empty())
		return;

	string sheetName = _Sheet;
	if (sheetName.find('.') == string::npos)
		sheetName += ".creature";

	const CSheetId id(sheetName);
	if (id == CSheetId::Unknown)
	{
		nlwarning("CInterface3DCreature: unknown creature sheet '%s'", sheetName.c_str());
		return;
	}
	const CCharacterSheet *ch = dynamic_cast<const CCharacterSheet *>(SheetMngr.get(id));
	if (ch == nullptr)
	{
		nlwarning("CInterface3DCreature: '%s' is not a creature sheet", sheetName.c_str());
		return;
	}

	_Scale = ch->Scale;

	// the skeleton, scaled like the world does
	const string skelName = ch->getSkelFilename();
	if (!skelName.empty())
	{
		_Skeleton = _Scene->createSkeleton(skelName);
		if (_Skeleton.empty())
			nlwarning("CInterface3DCreature: cannot create the skeleton '%s' of '%s'", skelName.c_str(), sheetName.c_str());
		else
		{
			_Skeleton.setScale(_Scale, _Scale, _Scale);
			// the camera of the view is far away (narrow fov): keep every bone and the full mesh detail
			_Skeleton.enableLOD(false);
			_Skeleton.changeMRMDistanceSetup(1000.0f, 1500.0f, 2000.0f);
		}
	}

	// the parts of the sheet (a creature without skeleton only has its body, like in the world)
	const CCharacterSheet::CEquipment *parts[] = { &ch->Body, &ch->Legs, &ch->Arms, &ch->Hands, &ch->Feet, &ch->Head, &ch->Face };
	const uint numParts = _Skeleton.empty() ? 1 : (uint)(sizeof(parts) / sizeof(parts[0]));
	bool hasBBox = false;
	CVector bmin, bmax;
	for (uint i = 0; i < numParts; ++i)
	{
		const CCharacterSheet::CEquipment &part = *parts[i];
		string shape = part.getItem();
		if (shape.empty())
			continue;

		sint color = part.Color;
		const string ext = CFile::getExtension(shape);
		if (ext == "item" || ext == "sitem")
		{
			// an item: its shape (and its color if the part has none)
			string itemShape;
			const CSheetId itemId(toLowerAscii(shape));
			if (itemId != CSheetId::Unknown)
			{
				const CItemSheet *item = dynamic_cast<const CItemSheet *>(SheetMngr.get(itemId));
				if (item != nullptr)
				{
					if (ch->Gender == GSGENDER::female && !item->getShapeFemale().empty())
						itemShape = item->getShapeFemale();
					else
						itemShape = item->getShape();
					if (color < 0)
						color = item->Color;
				}
			}
			shape = itemShape;
		}
		if (color < 0)
			color = 0;
		if (shape.empty() || shape == "none.shape")
			continue;

		UInstance inst = _Scene->createInstance(shape);
		if (inst.empty())
		{
			nlwarning("CInterface3DCreature: cannot create the instance '%s' of '%s'", shape.c_str(), sheetName.c_str());
			continue;
		}
		inst.selectTextureSet(part.Texture != -1 ? (uint)part.Texture : (uint)computeCurrSeason());
		CColorSlotManager::TIntCouple colors[4];
		colors[0].first = 0; colors[0].second = (uint)std::max<sint>(ch->Skin, 0);	// skin
		colors[1].first = 1; colors[1].second = (uint)color;						// user color
		colors[2].first = 2; colors[2].second = 0;									// hair
		colors[3].first = 3; colors[3].second = 0;									// eyes
		ColorSlotManager.setInstanceSlot(inst, colors, 4);

		if (!_Skeleton.empty())
		{
			const string bindPoint = part.getBindPoint();
			if (bindPoint.empty())
			{
				if (!_Skeleton.bindSkin(inst))
					nlwarning("CInterface3DCreature: cannot bind the skin '%s' of '%s' to the skeleton", shape.c_str(), sheetName.c_str());
			}
			else
			{
				const sint boneId = _Skeleton.getBoneIdByName(bindPoint);
				if (boneId != -1)
					_Skeleton.stickObject(inst, boneId);
				else
					nlwarning("CInterface3DCreature: the skeleton '%s' has no bone '%s'", skelName.c_str(), bindPoint.c_str());
			}
		}
		else
		{
			// without skeleton the sheet scale goes on the instance
			inst.setRelativeScale(CVector(_Scale, _Scale, _Scale));
		}
		_Instances.push_back(inst);

		// the bounding box (bind pose) of all the parts
		CAABBox b;
		inst.getShapeAABBox(b);
		if (!hasBBox)
		{
			bmin = b.getMin();
			bmax = b.getMax();
			hasBBox = true;
		}
		else
		{
			bmin.minof(bmin, b.getMin());
			bmax.maxof(bmax, b.getMax());
		}
	}
	if (hasBBox)
		_BBox.setMinMax(bmin * _Scale, bmax * _Scale);
	applyTransform();
	if (_ClusterSystem != nullptr)
		setClusterSystem(_ClusterSystem);

	// the idle animation of the animation set (the "normal" mode one, no item in hands), repeated. Without one: bind pose.
	do
	{
		if (_Skeleton.empty() || EAM == nullptr || ClientCfg.Light)
			break;
		const CAnimationSet *animSet = nullptr;
		computeAnimSet(animSet, MBEHAV::NORMAL, ch->getAnimSetBaseName(), nullptr, nullptr, false);
		if (animSet == nullptr)
			break;
		const CAnimationState *idle = animSet->getAnimationState(CAnimationStateSheet::Idle);
		if (idle == nullptr)
			break;
		// the first animation of the state is the standing one, the others are the fidgets (look around, sniff...)
		const CAnimation *anim = idle->getAnimation((CAnimation::TAnimId)0);
		UAnimationSet *uAnimSet = EAM->getAnimationSet();
		if (anim == nullptr || uAnimSet == nullptr || anim->id() >= uAnimSet->getNumAnimation())
			break;

		_PlayListManager = _Scene->createPlayListManager();
		if (_PlayListManager == nullptr)
			break;
		_PlayList = _PlayListManager->createPlayList(uAnimSet);
		if (_PlayList == nullptr)
		{
			_Scene->deletePlayListManager(_PlayListManager);
			_PlayListManager = nullptr;
			break;
		}
		_PlayList->registerTransform(_Skeleton);
		// the animation must not move or turn the creature
		uint channel = uAnimSet->getChannelIdByName("pos");
		if (channel != UAnimationSet::NotFound)
			_PlayList->enableChannel(channel, false);
		channel = uAnimSet->getChannelIdByName("rotquat");
		if (channel != UAnimationSet::NotFound)
			_PlayList->enableChannel(channel, false);

		// the cycle: idle, attack, idle, another animation of the set (the states the set lacks are left out)
		const uint numAnims = uAnimSet->getNumAnimation();
		const auto stateAnim = [&](CAnimationStateSheet::TAnimStateSheetId state, uint index) -> uint
		{
			const CAnimationState *st = animSet->getAnimationState(state);
			if (st == nullptr || index >= st->getNumAnimation())
				return ~0u;
			const CAnimation *a = st->getAnimation((CAnimation::TAnimId)index);
			return (a != nullptr && a->id() < numAnims) ? (uint)a->id() : ~0u;
		};
		const uint idleId = anim->id();
		uint attacks[2] = { ~0u, ~0u };
		uint numAttacks = 0;
		const CAnimationStateSheet::TAnimStateSheetId attackStates[] = { CAnimationStateSheet::Attack1, CAnimationStateSheet::Attack2, CAnimationStateSheet::DefaultAtkMiddle };
		for (uint i = 0; i < sizeof(attackStates) / sizeof(attackStates[0]) && numAttacks < 2; ++i)
		{
			const uint id = stateAnim(attackStates[i], 0);
			if (id != ~0u && (numAttacks == 0 || id != attacks[0]))
				attacks[numAttacks++] = id;
		}
		uint other = stateAnim(CAnimationStateSheet::Idle, 1);	// a fidget of the idle state
		if (other == idleId || other == attacks[0])
			other = ~0u;
		if (other == ~0u && attacks[1] != ~0u)
			other = attacks[1];
		if (other == ~0u)
			other = stateAnim(CAnimationStateSheet::Emote, 0);
		if (other == ~0u)
			other = stateAnim(CAnimationStateSheet::Walk, 0);
		if (other == idleId || other == attacks[0])
			other = ~0u;
		_Cycle.clear();
		CCycleStep step;
		step.Idle = true;
		step.AnimId = idleId;
		_Cycle.push_back(step);
		step.Idle = false;
		if (attacks[0] != ~0u)
		{
			step.AnimId = attacks[0];
			_Cycle.push_back(step);
		}
		if (other != ~0u)
		{
			step.Idle = true;
			step.AnimId = idleId;
			if (attacks[0] != ~0u)
				_Cycle.push_back(step);
			step.Idle = false;
			step.AnimId = other;
			_Cycle.push_back(step);
		}
		// where the idle stands (its root at the start): the others than idle keep that place
		_IdleRootXY = CVector::Null;
		if (EAM != nullptr && EAM->interpolate(idleId, 0.0, _IdleRootXY))
			_IdleRootXY.z = 0.f;
		else
			_IdleRootXY = CVector::Null;
		_AnimId = ~0u;
		_Fading = false;
		_CurSlot = MOVE;
		startStep(0, TimeInSec);
	} while (false);

	// a skinned shape's own box is not where the skeleton puts it: the center comes from the bones the skins use
	// (in the idle pose), the size is the larger of the bones' box and the meshes' box (the skin goes beyond the bones)
	if (!_Skeleton.empty())
	{
		CAABBox sb;
		if (_Skeleton.computeCurrentBBox(sb, _PlayList, _PlayList != nullptr ? TimeInSec : 0.0, false))
		{
			CVector half = sb.getHalfSize() * _Scale;
			if (hasBBox)
				half.maxof(half, _BBox.getHalfSize());
			_BBox.setCenter(sb.getCenter() * _Scale);
			_BBox.setHalfSize(half);
		}
	}

	applyTransform();
}

// ----------------------------------------------------------------------------
// CInterface3DCamera
// ----------------------------------------------------------------------------

// ----------------------------------------------------------------------------
bool CInterface3DCamera::parse (xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	if (!CInterfaceElement::parse(cur, parentGroup))
		return false;

	CXMLAutoPtr ptr((const char*)xmlGetProp (cur, (xmlChar*)"pos"));
	if (ptr) _Pos = convertVector(ptr);
	ptr = xmlGetProp (cur, (xmlChar*)"target");
	if (ptr) _Target = convertVector(ptr);
	ptr = xmlGetProp (cur, (xmlChar*)"fov");
	if (ptr) fromString((const char*)ptr, _FOV);
	ptr = xmlGetProp (cur, (xmlChar*)"roll");
	if (ptr) fromString((const char*)ptr, _Roll);

	return true;
}

// ----------------------------------------------------------------------------
void CInterface3DCamera::reset()
{
	setTgtX(getTgtX());
	_Rot = NLMISC::CVector(0,0,0);
}

// ----------------------------------------------------------------------------
// CInterface3DLight
// ----------------------------------------------------------------------------

// ----------------------------------------------------------------------------
CInterface3DLight::~CInterface3DLight()
{
	CInterface3DScene *pI3DS = dynamic_cast<CInterface3DScene *>(_Parent);
	nlassert(pI3DS != NULL);
	pI3DS->getScene()->deletePointLight(_Light);
}

// ----------------------------------------------------------------------------
bool CInterface3DLight::parse (xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	if (!CInterfaceElement::parse(cur, parentGroup))
		return false;

	_Light = dynamic_cast<CInterface3DScene*>(parentGroup)->getScene()->createPointLight();

	CXMLAutoPtr ptr((const char*)xmlGetProp (cur, (xmlChar*)"pos"));
	if (ptr) _Pos = convertVector(ptr);
	ptr = xmlGetProp (cur, (xmlChar*)"color");
	if (ptr) _Color = convertColor(ptr);
	ptr = xmlGetProp (cur, (xmlChar*)"near");
	if (ptr) fromString((const char*)ptr, _Near);
	ptr = xmlGetProp (cur, (xmlChar*)"far");
	if (ptr) fromString((const char*)ptr, _Far);

	_Light.setPos(_Pos);
	_Light.setAmbient (CRGBA(0,0,0));
	_Light.setDiffuse (CRGBA(255,255,255));
	_Light.setSpecular (CRGBA(255,255,255));
	_Light.setColor (_Color);
	_Light.setupAttenuation (_Near, _Far);

	return true;
}

// ----------------------------------------------------------------------------
void CInterface3DLight::setPosX(float f)
{
	_Pos.x = f;
	_Light.setPos(_Pos);
}

// ----------------------------------------------------------------------------
void CInterface3DLight::setPosY(float f)
{
	_Pos.y = f;
	_Light.setPos(_Pos);
}

// ----------------------------------------------------------------------------
void CInterface3DLight::setPosZ(float f)
{
	_Pos.z = f;
	_Light.setPos(_Pos);
}

// ----------------------------------------------------------------------------
void CInterface3DLight::setNear(float f)
{
	_Near = f;
	_Light.setupAttenuation (_Near, _Far);
}

// ----------------------------------------------------------------------------
void CInterface3DLight::setFar(float f)
{
	_Far = f;
	_Light.setupAttenuation (_Near, _Far);
}

// ----------------------------------------------------------------------------
void CInterface3DLight::setColR(sint32 f)
{
	_Color.R = (uint8)f;
	_Light.setColor (_Color);
}

// ----------------------------------------------------------------------------
void CInterface3DLight::setColG(sint32 f)
{
	_Color.G = (uint8)f;
	_Light.setColor (_Color);
}

// ----------------------------------------------------------------------------
void CInterface3DLight::setColB(sint32 f)
{
	_Color.B = (uint8)f;
	_Light.setColor (_Color);
}

// ----------------------------------------------------------------------------
// CInterface3DFX
// ----------------------------------------------------------------------------

// ----------------------------------------------------------------------------
CInterface3DFX::~CInterface3DFX()
{
}

// ----------------------------------------------------------------------------
bool CInterface3DFX::parse (xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	if (!CInterfaceElement::parse(cur, parentGroup))
		return false;

	CXMLAutoPtr ptr((const char*)xmlGetProp (cur, (xmlChar*)"pos"));
	if (ptr) _Pos = convertVector(ptr);

	ptr = xmlGetProp (cur, (xmlChar*)"rot");
	if (ptr) _Rot = convertVector(ptr);

	ptr = xmlGetProp (cur, (xmlChar*)"name");
	if (ptr) _Name = toLowerAscii((const char*)ptr);

	return true;
}

// ----------------------------------------------------------------------------
void CInterface3DFX::checkCoords()
{
	if (!_FX.empty())
	{
		if (!_FX.isValid())
		{
			CInterface3DScene *pI3DS = dynamic_cast<CInterface3DScene*>(_Parent);
			nlassert(pI3DS != NULL);
			pI3DS->getScene()->deleteInstance(_FX);
		}
	}
}

// ----------------------------------------------------------------------------
float CInterface3DFX::getPosX () const
{
	return _Pos.x;
}

// ----------------------------------------------------------------------------
float CInterface3DFX::getPosY () const
{
	return _Pos.y;
}

// ----------------------------------------------------------------------------
float CInterface3DFX::getPosZ () const
{
	return _Pos.z;
}

// ----------------------------------------------------------------------------
void CInterface3DFX::setPosX (float f)
{
	_Pos.x = f;
	if (!_FX.empty()) _FX.setPos (_Pos);
}

// ----------------------------------------------------------------------------
void CInterface3DFX::setPosY (float f)
{
	_Pos.y = f;
	if (!_FX.empty()) _FX.setPos (_Pos);
}

// ----------------------------------------------------------------------------
void CInterface3DFX::setPosZ (float f)
{
	_Pos.z = f;
	if (!_FX.empty()) _FX.setPos (_Pos);
}

// ----------------------------------------------------------------------------
float CInterface3DFX::getRotX () const
{
	return _Rot.x / ((float)(NLMISC::Pi / 180));
}

// ----------------------------------------------------------------------------
float CInterface3DFX::getRotY () const
{
	return _Rot.y / ((float)(NLMISC::Pi / 180));
}

// ----------------------------------------------------------------------------
float CInterface3DFX::getRotZ () const
{
	return _Rot.z / ((float)(NLMISC::Pi / 180));
}

// ----------------------------------------------------------------------------
void CInterface3DFX::setRotX (float f)
{
	_Rot.x = f;
	if (!_FX.empty()) _FX.setRotEuler(_Rot);
}

// ----------------------------------------------------------------------------
void CInterface3DFX::setRotY (float f)
{
	_Rot.y = f;
	if (!_FX.empty()) _FX.setRotEuler(_Rot);
}

// ----------------------------------------------------------------------------
void CInterface3DFX::setRotZ (float f)
{
	_Rot.z = f;
	if (!_FX.empty()) _FX.setRotEuler(_Rot);
}

// ----------------------------------------------------------------------------
std::string CInterface3DFX::getName() const
{
	return _Name;
}

// ----------------------------------------------------------------------------
void        CInterface3DFX::setName (const std::string &ht)
{
	_Name = ht;
	if (!_FX.empty())
		setStarted (true);
}

// ----------------------------------------------------------------------------
bool CInterface3DFX::getStarted() const
{
	return (!_FX.empty());
}

// ----------------------------------------------------------------------------
void CInterface3DFX::setStarted (bool b)
{
	if (b == true)
	{
		CInterface3DScene *pI3DS = dynamic_cast<CInterface3DScene*>(_Parent);
		nlassert(pI3DS != NULL);
		if (!_FX.empty())
			pI3DS->getScene()->deleteInstance(_FX);
		_FX.cast (pI3DS->getScene()->createInstance(_Name));
		if (_FX.empty())
			return;
		_FX.setTransformMode(UTransformable::RotEuler);
		_FX.setPos (_Pos);
		_FX.setRotEuler (_Rot.x, _Rot.y, _Rot.z);
	}
	else
	{
		CInterface3DScene *pI3DS = dynamic_cast<CInterface3DScene*>(_Parent);
		nlassert(pI3DS != NULL);
		if (!_FX.empty())
			pI3DS->getScene()->deleteInstance(_FX);
		_FX = nullptr;
	}
}




/* end of interface_3d_scene.cpp */
