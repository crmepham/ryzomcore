// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010-2018  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2013  Laszlo KIS-ADAM (dfighter) <dfighter1985@gmail.com>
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



#ifndef RZ_INTERFACE_SCENE_3D_H
#define RZ_INTERFACE_SCENE_3D_H

#include "nel/gui/interface_group.h"
#include "nel/3d/u_point_light.h"
#include "nel/3d/u_particle_system_instance.h"
#include "nel/3d/u_instance.h"
#include "nel/3d/u_skeleton.h"
#include "nel/misc/aabbox.h"

class CCharacter3D;

class CInterface3DCharacter;
class CInterface3DShape;
class CInterface3DCreature;
class CInterface3DIG;
class CInterface3DCamera;
class CInterface3DLight;
class CInterface3DFX;

namespace NL3D
{
	class UParticleSystemInstance;
	class UAnimationSet;
	class UScene;
	class UPlayList;
	class UPlayListManager;
}

/**
 * class managing all 3d elements
 * \author Matthieu 'TrapII' Besson
 * \author Nevrax France
 * \date 2003
 */
class CInterface3DScene : public CInterfaceGroup
{

public:

	CInterface3DScene(const TCtorParam &param);
	virtual ~CInterface3DScene() NL_OVERRIDE;

	virtual bool parse (xmlNodePtr cur, CInterfaceGroup *parentGroup) NL_OVERRIDE;

	virtual void checkCoords() NL_OVERRIDE;

	virtual void updateCoords () NL_OVERRIDE;

	virtual void draw () NL_OVERRIDE;

	virtual bool handleEvent (const NLGUI::CEventDescriptor &eventDesc) NL_OVERRIDE;

	virtual CInterfaceElement* getElement (const std::string &id) NL_OVERRIDE;

	NL3D::UScene *getScene() { return _Scene; }

	std::string getCurrentCamera() const;
	void setCurrentCamera(const std::string &sCameraName);

	std::string getCurrentClusterSystem () const;
	void setCurrentClusterSystem(const std::string &sCameraName);

	float getRotFactor() const { return _RotZFactor; }
	void setRotFactor(float f) { _RotZFactor = f; }

	void setFlareContext(uint context) { _Scene->setFlareContext(context); }

	float getDistLimitMin() const { return _DistLimitMin;}
	void  setDistLimitMin(float limitMin) { _DistLimitMin = limitMin;}

	float getDistLimitMax() const { return _DistLimitMax;}
	void  setDistLimitMax(float limitMax) { _DistLimitMax = limitMax;}

	REFLECT_EXPORT_START(CInterface3DScene, CInterfaceGroup)
		REFLECT_STRING ("curcam", getCurrentCamera, setCurrentCamera);
		REFLECT_STRING ("curcs", getCurrentClusterSystem, setCurrentClusterSystem);
		REFLECT_FLOAT ("rotzfactor", getRotFactor, setRotFactor);
		REFLECT_FLOAT ("distlimitmin", getDistLimitMin, setDistLimitMin);
		REFLECT_FLOAT ("distlimitmax", getDistLimitMax, setDistLimitMax);
	REFLECT_EXPORT_END

	void remove(NL3D::UInstanceGroup *pIG);

	uint					getCharacter3DCount() const { return (uint)_Characters.size(); }
	CInterface3DCharacter	*getCharacter3D(uint index);

	CInterface3DCamera		*getCamera(uint index);

protected:

	// If this value is not NULL the current scene is just a view onto another one
	CInterface3DScene		*_Ref3DScene;

	// Parsed properties
	NL3D::UScene			*_Scene;		// The scene containing all the 3D elements
	uint					_CurrentCamera;
	uint					_CurrentCS;		// Current Cluster System
	// The AutoAnimSet (if some auto_anim)
	NL3D::UAnimationSet		*_AutoAnimSet;

	std::vector<CInterface3DCharacter*>	_Characters;
	std::vector<CInterface3DShape*>		_Shapes;
	std::vector<CInterface3DCreature*>	_Creatures;
	std::vector<CInterface3DIG*>		_IGs;
	std::vector<CInterface3DCamera*>	_Cameras;
	std::vector<CInterface3DLight*>		_Lights;
	std::vector<CInterface3DFX*>		_FXs;

	// Mouse event handling
	bool _UserInteraction;
	float _RotZLimitMin, _RotZLimitMax;
	float _RotZFactor;
	float _RotYLimitMin, _RotYLimitMax;
	float _RotYFactor;

	float _DistLimitMin, _DistLimitMax;
	float _DistFactor;

	bool _MouseLDown, _MouseRDown;
	sint32 _MouseLDownX, _MouseRDownX;
	sint32 _MouseLDownY, _MouseRDownY;

	void mouseLMove (sint32 dx, sint32 dy);
	void mouseRMove (sint32 dx, sint32 dy);

};

/**
 * class managing character 3d elements
 * \author Matthieu 'TrapII' Besson
 * \author Nevrax France
 * \date 2003
 */
class CInterface3DCharacter : public CInterfaceElement
{
public:
	CInterface3DCharacter();
	virtual ~CInterface3DCharacter() NL_OVERRIDE;

	virtual bool parse (xmlNodePtr cur, CInterfaceGroup *parentGroup) NL_OVERRIDE;

	virtual void checkCoords() NL_OVERRIDE;

	void setClusterSystem (NL3D::UInstanceGroup *pIG);

	float getRotX () const;
	float getRotY () const;
	float getRotZ () const;

	void setRotX (float f);
	void setRotY (float f);
	void setRotZ (float f);

	float getPosX () const;
	float getPosY () const;
	float getPosZ () const;

	void setPosX (float f);
	void setPosY (float f);
	void setPosZ (float f);

	float getHeadX () const;
	float getHeadY () const;
	float getHeadZ () const;

	void setHeadX (float /* f */) {}
	void setHeadY (float /* f */) {}
	void setHeadZ (float /* f */) {}

	sint32 getAnim () const {return 0;}
	void setAnim (sint32 anim);

	CCharacter3D * getCharacter3D() { return _Char3D; }

	void			setPeople(const std::string & people);
	std::string		getPeople() const;

	void			setSex(bool male);
	bool			getSex() const;

	void setupCharacter3D(sint32 slot);
	int luaSetupCharacter3D(CLuaState &ls);

	// active/inactive LOD of skeleton
	int luaEnableLOD(CLuaState &ls);


	REFLECT_EXPORT_START(CInterface3DCharacter, CInterfaceElement)
		REFLECT_LUA_METHOD("setupCharacter3D", luaSetupCharacter3D);
		REFLECT_LUA_METHOD("enableLOD", luaEnableLOD);
		REFLECT_FLOAT ("headx", getHeadX, setHeadX);
		REFLECT_FLOAT ("heady", getHeadY, setHeadY);
		REFLECT_FLOAT ("headz", getHeadZ, setHeadZ);
		REFLECT_FLOAT ("posx", getPosX, setPosX);
		REFLECT_FLOAT ("posy", getPosY, setPosY);
		REFLECT_FLOAT ("posz", getPosZ, setPosZ);
		REFLECT_FLOAT ("rotx", getRotX, setRotX);
		REFLECT_FLOAT ("roty", getRotY, setRotY);
		REFLECT_FLOAT ("rotz", getRotZ, setRotZ);
		REFLECT_SINT32 ("anim", getAnim, setAnim);
		REFLECT_STRING ("people", getPeople, setPeople);
		REFLECT_BOOL   ("sex", getSex, setSex);
	REFLECT_EXPORT_END

protected:
	CCharacter3D *_Char3D;
	std::string _DBLink;
};

/**
 * class managing shape instance 3d elements
 * \author Matthieu 'TrapII' Besson
 * \author Nevrax France
 * \date 2003
 */
class CInterface3DShape : public CInterfaceElement
{
public:
	CInterface3DShape()
	{
		_Instance = nullptr;
		_Pos = NLMISC::CVector(0,0,0);
		_Rot = NLMISC::CVector(0,0,0);
	}

	virtual ~CInterface3DShape() NL_OVERRIDE;

	virtual bool parse (xmlNodePtr cur, CInterfaceGroup *parentGroup) NL_OVERRIDE;

	NL3D::UInstance getShape() { return _Instance; }

	float getPosX () const;
	float getPosY () const;
	float getPosZ () const;

	void setPosX (float f);
	void setPosY (float f);
	void setPosZ (float f);

	float getRotX () const;
	float getRotY () const;
	float getRotZ () const;

	void setRotX (float f);
	void setRotY (float f);
	void setRotZ (float f);

	std::string getName() const;
	void        setName (const std::string &ht);

	// the untransformed bounding box of the shape (0 if there is no shape): the longest side and the center (read only)
	float getBBoxSize() const;
	float getBBoxCenterX() const;
	float getBBoxCenterY() const;
	float getBBoxCenterZ() const;
	float getBBoxHalfX() const;
	float getBBoxHalfY() const;
	float getBBoxHalfZ() const;
	void  setBBoxIgnored (float) {}

	REFLECT_EXPORT_START(CInterface3DShape, CInterfaceElement)
		REFLECT_FLOAT ("posx", getPosX, setPosX);
		REFLECT_FLOAT ("posy", getPosY, setPosY);
		REFLECT_FLOAT ("posz", getPosZ, setPosZ);
		REFLECT_FLOAT ("rotx", getRotX, setRotX);
		REFLECT_FLOAT ("roty", getRotY, setRotY);
		REFLECT_FLOAT ("rotz", getRotZ, setRotZ);
		REFLECT_STRING ("name", getName, setName);
		REFLECT_FLOAT ("bsize", getBBoxSize, setBBoxIgnored);
		REFLECT_FLOAT ("bcx", getBBoxCenterX, setBBoxIgnored);
		REFLECT_FLOAT ("bcy", getBBoxCenterY, setBBoxIgnored);
		REFLECT_FLOAT ("bcz", getBBoxCenterZ, setBBoxIgnored);
		REFLECT_FLOAT ("bhx", getBBoxHalfX, setBBoxIgnored);
		REFLECT_FLOAT ("bhy", getBBoxHalfY, setBBoxIgnored);
		REFLECT_FLOAT ("bhz", getBBoxHalfZ, setBBoxIgnored);
	REFLECT_EXPORT_END

protected:

	NL3D::UInstance _Instance;
	NLMISC::CVector _Pos;
	NLMISC::CVector _Rot;
	std::string _Name;
};

/**
 * Classic+: a creature of the world (skeleton, body parts bound to it, idle animation) shown in an interface scene,
 * built from a creature sheet like CCharacterCL does (e.g. the Bestiary window)
 */
class CInterface3DCreature : public CInterfaceElement
{
public:
	CInterface3DCreature();
	virtual ~CInterface3DCreature() NL_OVERRIDE;

	virtual bool parse (xmlNodePtr cur, CInterfaceGroup *parentGroup) NL_OVERRIDE;
	virtual void checkCoords() NL_OVERRIDE;

	void setClusterSystem (NL3D::UInstanceGroup *pIG);

	float getPosX () const { return _Pos.x; }
	float getPosY () const { return _Pos.y; }
	float getPosZ () const { return _Pos.z; }
	void setPosX (float f) { _Pos.x = f; applyTransform(); }
	void setPosY (float f) { _Pos.y = f; applyTransform(); }
	void setPosZ (float f) { _Pos.z = f; applyTransform(); }

	// rotations in degrees
	float getRotX () const { return _Rot.x / ((float)(NLMISC::Pi / 180)); }
	float getRotY () const { return _Rot.y / ((float)(NLMISC::Pi / 180)); }
	float getRotZ () const { return _Rot.z / ((float)(NLMISC::Pi / 180)); }
	void setRotX (float f) { _Rot.x = f * ((float)(NLMISC::Pi / 180)); applyTransform(); }
	void setRotY (float f) { _Rot.y = f * ((float)(NLMISC::Pi / 180)); applyTransform(); }
	void setRotZ (float f) { _Rot.z = f * ((float)(NLMISC::Pi / 180)); applyTransform(); }

	// the creature sheet ("chdfa1.creature"); setting it rebuilds the creature, an empty or unknown one shows nothing
	std::string getSheet() const { return _Sheet; }
	void        setSheet (const std::string &sheet);

	// the untransformed bounding box of the creature in its bind pose, scale of the sheet applied (0 if nothing is shown)
	float getBBoxSize() const;
	float getBBoxCenterX() const { return _BBox.getCenter().x; }
	float getBBoxCenterY() const { return _BBox.getCenter().y; }
	float getBBoxCenterZ() const { return _BBox.getCenter().z; }
	float getBBoxHalfX() const { return _BBox.getHalfSize().x; }
	float getBBoxHalfY() const { return _BBox.getHalfSize().y; }
	float getBBoxHalfZ() const { return _BBox.getHalfSize().z; }
	void  setBBoxIgnored (float) {}
	// raised when the box is measured again on the drawn creature (the frame after it first shows): the view refits then
	sint32 getBBoxVersion() const { return _BBoxVersion; }
	void   setBBoxVersionIgnored (sint32) {}

	REFLECT_EXPORT_START(CInterface3DCreature, CInterfaceElement)
		REFLECT_FLOAT ("posx", getPosX, setPosX);
		REFLECT_FLOAT ("posy", getPosY, setPosY);
		REFLECT_FLOAT ("posz", getPosZ, setPosZ);
		REFLECT_FLOAT ("rotx", getRotX, setRotX);
		REFLECT_FLOAT ("roty", getRotY, setRotY);
		REFLECT_FLOAT ("rotz", getRotZ, setRotZ);
		REFLECT_STRING ("sheet", getSheet, setSheet);
		REFLECT_FLOAT ("bsize", getBBoxSize, setBBoxIgnored);
		REFLECT_FLOAT ("bcx", getBBoxCenterX, setBBoxIgnored);
		REFLECT_FLOAT ("bcy", getBBoxCenterY, setBBoxIgnored);
		REFLECT_FLOAT ("bcz", getBBoxCenterZ, setBBoxIgnored);
		REFLECT_FLOAT ("bhx", getBBoxHalfX, setBBoxIgnored);
		REFLECT_FLOAT ("bhy", getBBoxHalfY, setBBoxIgnored);
		REFLECT_FLOAT ("bhz", getBBoxHalfZ, setBBoxIgnored);
		REFLECT_SINT32 ("bver", getBBoxVersion, setBBoxVersionIgnored);
	REFLECT_EXPORT_END

protected:
	void build();
	void clear();
	void applyTransform();
	void updateCycle();
	void startStep (uint step, double origin);

	NL3D::UScene					*_Scene;			// scene the creature lives in (valid until the scene is deleted, after the elements)
	std::string						_Sheet;
	NLMISC::CVector					_Pos;
	NLMISC::CVector					_Rot;
	float							_Scale;				// scale of the creature sheet
	NL3D::USkeleton					_Skeleton;			// empty for a creature without skeleton
	std::vector<NL3D::UInstance>	_Instances;			// body parts (bound to the skeleton) or the single instance of a creature without skeleton
	NL3D::UPlayListManager			*_PlayListManager;
	NL3D::UPlayList					*_PlayList;
	NLMISC::CAABBox					_BBox;
	sint32							_BBoxVersion;
	NLMISC::CVector					_IdleRootXY;	// the root of the idle at its start, z 0: the place the other animations keep
	uint							_AnimId;			// the idle animation playing (its root track turns and moves the skeleton), ~0 if none
	double							_AnimOrigin;
	bool							_BBoxDrawn;			// _BBox comes from the drawn bones
	// the animation cycle of the preview: idle, attack, idle, another animation (a single idle if the set has no other)
	struct CCycleStep
	{
		uint	AnimId;
		bool	Idle;
	};
	std::vector<CCycleStep>			_Cycle;
	uint							_CycleIdx;			// step playing
	uint8							_CurSlot;			// play list slot of the step playing (the other one fades out)
	bool							_AnimIdle;			// the step playing is an idle one (its root keeps its horizontal move)
	bool							_Fading;			// the previous step fades out (slot 1 - _CurSlot)
	double							_FadeStart;
	uint							_PrevAnimId;
	double							_PrevOrigin;
	bool							_PrevIdle;
	NL3D::UInstanceGroup			*_ClusterSystem;
};

/**
 * class managing instance group 3d elements
 * \author Matthieu 'TrapII' Besson
 * \author Nevrax France
 * \date 2003
 */
class CInterface3DIG : public CInterfaceElement
{
public:
	CInterface3DIG()
	{
		_IG = nullptr;
		_Pos = NLMISC::CVector(0,0,0);
		_Rot = NLMISC::CVector(0,0,0);
	}

	virtual ~CInterface3DIG() NL_OVERRIDE;

	virtual bool parse (xmlNodePtr cur, CInterfaceGroup *parentGroup) NL_OVERRIDE;

	NL3D::UInstanceGroup *getIG() { return _IG; }

	float getPosX () const;
	float getPosY () const;
	float getPosZ () const;

	void setPosX (float f);
	void setPosY (float f);
	void setPosZ (float f);

	float getRotX () const;
	float getRotY () const;
	float getRotZ () const;

	void setRotX (float f);
	void setRotY (float f);
	void setRotZ (float f);

	std::string getName() const;
	void        setName (const std::string &ht);

	// the untransformed bounding box of the shape (0 if there is no shape): the longest side and the center (read only)
	float getBBoxSize() const;
	float getBBoxCenterX() const;
	float getBBoxCenterY() const;
	float getBBoxCenterZ() const;
	void  setBBoxIgnored (float) {}

	REFLECT_EXPORT_START(CInterface3DIG, CInterfaceElement)
		REFLECT_FLOAT ("posx", getPosX, setPosX);
		REFLECT_FLOAT ("posy", getPosY, setPosY);
		REFLECT_FLOAT ("posz", getPosZ, setPosZ);
		REFLECT_FLOAT ("rotx", getRotX, setRotX);
		REFLECT_FLOAT ("roty", getRotY, setRotY);
		REFLECT_FLOAT ("rotz", getRotZ, setRotZ);
		REFLECT_STRING ("name", getName, setName);
	REFLECT_EXPORT_END

protected:

	NL3D::UInstanceGroup *_IG;
	NLMISC::CVector _Pos;
	NLMISC::CVector _Rot;
	std::string _Name;
};

/**
 * class managing camera 3d elements
 * \author Matthieu 'TrapII' Besson
 * \author Nevrax France
 * \date 2003
 */
class CInterface3DCamera : public CInterfaceElement
{

public:

	CInterface3DCamera()
	{
		_Rot = NLMISC::CVector(0,0,0);
		_Pos = NLMISC::CVector(0,0,0);
		_Target = NLMISC::CVector(0,0,1);
		_FOV = 36.0f;
		_Roll = 0;
		_Dist = 0;
	}

	virtual bool parse (xmlNodePtr cur, CInterfaceGroup *parentGroup) NL_OVERRIDE;
	float getFOV()				{ return _FOV; }
	NLMISC::CVector getPos()	{ return _Pos; }
	NLMISC::CVector getTarget() { return _Target; }

	void setRoll(float f)	{ _Roll = f; }
	float getRoll()	const	{ return _Roll; }
	void setFOV(float f)	{ _FOV = f; }
	float getFOV()	const	{ return _FOV; }

	void setPosX(float f)	{ _Pos.x = f; _Dist = (_Pos-_Target).norm(); }
	void setPosY(float f)	{ _Pos.y = f; _Dist = (_Pos-_Target).norm(); }
	void setPosZ(float f)	{ _Pos.z = f; _Dist = (_Pos-_Target).norm(); }

	float getPosX()	const	{ return _Pos.x; }
	float getPosY()	const	{ return _Pos.y; }
	float getPosZ()	const	{ return _Pos.z; }

	void setTgtX(float f)	{ _Target.x = f; _Dist = (_Pos-_Target).norm(); }
	void setTgtY(float f)	{ _Target.y = f; _Dist = (_Pos-_Target).norm(); }
	void setTgtZ(float f)	{ _Target.z = f; _Dist = (_Pos-_Target).norm(); }

	float getTgtX()	const	{ return _Target.x; }
	float getTgtY()	const	{ return _Target.y; }
	float getTgtZ()	const	{ return _Target.z; }

	REFLECT_EXPORT_START(CInterface3DCamera, CInterfaceElement)
		REFLECT_FLOAT ("posx", getPosX, setPosX);
		REFLECT_FLOAT ("posy", getPosY, setPosY);
		REFLECT_FLOAT ("posz", getPosZ, setPosZ);
		REFLECT_FLOAT ("tgtx", getTgtX, setTgtX);
		REFLECT_FLOAT ("tgty", getTgtY, setTgtY);
		REFLECT_FLOAT ("tgtz", getTgtZ, setTgtZ);
		REFLECT_FLOAT ("fov", getFOV, setFOV);
		REFLECT_FLOAT ("roll", getRoll, setRoll);
	REFLECT_EXPORT_END

	float getRotZ()	const	{ return _Rot.z; }
	void setRotZ(float f)	{ _Rot.z = f; }

	float getRotY()	const	{ return _Rot.y; }
	void setRotY(float f)	{ _Rot.y = f; }

	float getDist()	const	{ return _Dist; }
	void setDist(float f)	{ _Dist = f; }

	void reset(); // Reset user interaction

protected:

	NLMISC::CVector _Rot;
	float			_Dist;

	NLMISC::CVector _Pos;
	NLMISC::CVector _Target;
	float _Roll;
	float _FOV;
};

/**
 * class managing light 3d elements
 * \author Matthieu 'TrapII' Besson
 * \author Nevrax France
 * \date 2003
 */
class CInterface3DLight : public CInterfaceElement
{
public:
	CInterface3DLight()
	{
		_Pos = NLMISC::CVector(0,0,0);
		_Near = 1.0f;
		_Far = 4.0f;
		_Color = NLMISC::CRGBA(255,255,255);
		_Light = nullptr;
	}

	virtual ~CInterface3DLight() NL_OVERRIDE;

	virtual bool parse (xmlNodePtr cur, CInterfaceGroup *parentGroup) NL_OVERRIDE;

	float getPosX() const	{ return _Pos.x; }
	float getPosY() const	{ return _Pos.y; }
	float getPosZ() const	{ return _Pos.z; }

	void setPosX(float f);
	void setPosY(float f);
	void setPosZ(float f);

	float getNear() const	{ return _Near; }
	float getFar() const	{ return _Far; }

	void setNear(float f);
	void setFar(float f);

	sint32 getColR() const	{ return _Color.R; }
	sint32 getColG() const	{ return _Color.G; }
	sint32 getColB() const	{ return _Color.B; }

	void setColR(sint32 f);
	void setColG(sint32 f);
	void setColB(sint32 f);

	REFLECT_EXPORT_START(CInterface3DLight, CInterfaceElement)
		REFLECT_FLOAT ("posx", getPosX, setPosX);
		REFLECT_FLOAT ("posy", getPosY, setPosY);
		REFLECT_FLOAT ("posz", getPosZ, setPosZ);
		REFLECT_FLOAT ("near", getNear, setNear);
		REFLECT_FLOAT ("far",  getFar, setFar);
		REFLECT_SINT32 ("colr", getColR, setColR);
		REFLECT_SINT32 ("colg", getColG, setColG);
		REFLECT_SINT32 ("colb", getColB, setColB);
	REFLECT_EXPORT_END

protected:

	NLMISC::CVector _Pos;
	float _Near, _Far;
	NLMISC::CRGBA _Color;

	NL3D::UPointLight _Light;
};


/**
 * class managing fx 3d elements
 * \author Matthieu 'TrapII' Besson
 * \author Nevrax France
 * \date 2003
 */
class CInterface3DFX : public CInterfaceElement
{
public:
	CInterface3DFX()
	{
		_Pos = NLMISC::CVector(0,0,0);
		_FX = nullptr;
	}

	virtual ~CInterface3DFX() NL_OVERRIDE;

	virtual bool parse (xmlNodePtr cur, CInterfaceGroup *parentGroup) NL_OVERRIDE;

	virtual void checkCoords() NL_OVERRIDE;

	NL3D::UParticleSystemInstance getPS() { return _FX; }

	float getPosX () const;
	float getPosY () const;
	float getPosZ () const;

	void setPosX (float f);
	void setPosY (float f);
	void setPosZ (float f);

	float getRotX () const;
	float getRotY () const;
	float getRotZ () const;

	void setRotX (float f);
	void setRotY (float f);
	void setRotZ (float f);

	std::string getName() const;
	void        setName (const std::string &ht);

	// the untransformed bounding box of the shape (0 if there is no shape): the longest side and the center (read only)
	float getBBoxSize() const;
	float getBBoxCenterX() const;
	float getBBoxCenterY() const;
	float getBBoxCenterZ() const;
	void  setBBoxIgnored (float) {}

	bool getStarted() const;
	void setStarted (bool b);

	REFLECT_EXPORT_START(CInterface3DFX, CInterfaceElement)
		REFLECT_FLOAT ("posx", getPosX, setPosX);
		REFLECT_FLOAT ("posy", getPosY, setPosY);
		REFLECT_FLOAT ("posz", getPosZ, setPosZ);
		REFLECT_FLOAT ("rotx", getRotX, setRotX);
		REFLECT_FLOAT ("roty", getRotY, setRotY);
		REFLECT_FLOAT ("rotz", getRotZ, setRotZ);
		REFLECT_STRING ("name", getName, setName);
		REFLECT_BOOL ("started", getStarted, setStarted);
	REFLECT_EXPORT_END

protected:

	NL3D::UParticleSystemInstance _FX;

	NLMISC::CVector _Pos;
	NLMISC::CVector _Rot;
	std::string		_Name;
};


#endif // RZ_INTERFACE_SCENE_3D_H

/* end of interface_3d_scene.h */


