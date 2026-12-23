//===----------------------------------------------------------------------===//
//
// Part of the codefury, under the MIT License.
// See LICENSE for license information.
// SPDX-License-Identifier: MIT
//
//===----------------------------------------------------------------------===//

#ifndef SHADER_TYPES_H
#define SHADER_TYPES_H

#pragma once

#include "Matrix4.h"
#include "Vector4.h"
#include "renderer/Renderer.h"
#include "shaders/ShaderBindings.h"

// CF_BINDING_SCENE
struct CfScene_t
{
	CMatrix4 m_LightSpaceMatrix;
	CVector4 m_ShadowMapParams;
	CVector4 m_ShadowBiasParams;
	CVector4 m_Time;
	CVector4 m_ShadowLightDir;
	CVector4 m_ShadowProjX;
	CVector4 m_ShadowProjY;
	CVector4 m_ShadowProjZ;
	CVector4 m_FogColor;
	CVector4 m_FogParams;
	CVector4 m_Wind;
	CVector4 m_CascadeScale[4];
	CVector4 m_CascadeOffset[4];
	CVector4 m_CascadeParams;
	// x: TonemappingMode_t, y: exposure scale
	CVector4 m_TonemappingParams;
}; // 384 bytes

// CF_BINDING_LIGHTING
struct CfLighting_t
{
	CVector4 m_LightData[CF_MAX_LIGHTS * 2];
	float32 m_NumLights;
	float32 m_IsAddPass;
	float32 m_IBLLuminance;
	float32 m_CurrentLightIndex;
	// Irradiance SH as L0/L1 (g_SHA*) and L2 (g_SHB*, g_SHC) vectors
	CVector4 m_SHAr;
	CVector4 m_SHAg;
	CVector4 m_SHAb;
	CVector4 m_SHBr;
	CVector4 m_SHBg;
	CVector4 m_SHBb;
	CVector4 m_SHC;
	// x: specular AA variance (0 off), y: specular AA threshold
	CVector4 m_SpecularAAParams;
	// x: shadow bias, y: shadow strength, per light
	CVector4 m_LightShadowData[CF_MAX_LIGHTS];
}; // 528 bytes

// CF_BINDING_CAMERA
struct CfCamera_t
{
	CVector4 m_Pos;
	CVector4 m_Right;
	CVector4 m_Up;
	CVector4 m_Forward;
	float32 m_TanHalfFOV;
	float32 m_AspectRatio;
	float32 m_WorldXZ[2];
	CVector4 m_Clip;
}; // 96 bytes

// CF_BINDING_MODEL
struct CfModel_t
{
	CMatrix4 m_MVP;
	CMatrix4 m_Model;
}; // 128 bytes

// CF_BINDING_TERRAIN_NODE
struct CfTerrainNode_t
{
	CVector4 m_BaseUV;
	CVector4 m_LayerScale;
	CVector4 m_LayerOffsetX;
	CVector4 m_LayerOffsetZ;
}; // 64 bytes

class CShaderLayouts
{
public:
	static UniformBlockLayout_t GetSceneLayout()
	{
		UniformBlockLayout_t layout;
		layout.m_UniformNames.AddToTail("g_LightSpaceMatrix");
		layout.m_UniformNames.AddToTail("g_ShadowMapParams");
		layout.m_UniformNames.AddToTail("g_ShadowBiasParams");
		layout.m_UniformNames.AddToTail("g_Time");
		layout.m_UniformNames.AddToTail("g_ShadowLightDir");
		layout.m_UniformNames.AddToTail("g_ShadowProjX");
		layout.m_UniformNames.AddToTail("g_ShadowProjY");
		layout.m_UniformNames.AddToTail("g_ShadowProjZ");
		layout.m_UniformNames.AddToTail("g_FogColor");
		layout.m_UniformNames.AddToTail("g_FogParams");
		layout.m_UniformNames.AddToTail("g_Wind");
		layout.m_UniformNames.AddToTail("g_CascadeScale0");
		layout.m_UniformNames.AddToTail("g_CascadeScale1");
		layout.m_UniformNames.AddToTail("g_CascadeScale2");
		layout.m_UniformNames.AddToTail("g_CascadeScale3");
		layout.m_UniformNames.AddToTail("g_CascadeOffset0");
		layout.m_UniformNames.AddToTail("g_CascadeOffset1");
		layout.m_UniformNames.AddToTail("g_CascadeOffset2");
		layout.m_UniformNames.AddToTail("g_CascadeOffset3");
		layout.m_UniformNames.AddToTail("g_CascadeParams");
		layout.m_UniformNames.AddToTail("g_TonemappingParams");
		layout.m_UniformOffsets.AddToTail(0);
		layout.m_UniformOffsets.AddToTail(64);
		layout.m_UniformOffsets.AddToTail(80);
		layout.m_UniformOffsets.AddToTail(96);
		layout.m_UniformOffsets.AddToTail(112);
		layout.m_UniformOffsets.AddToTail(128);
		layout.m_UniformOffsets.AddToTail(144);
		layout.m_UniformOffsets.AddToTail(160);
		layout.m_UniformOffsets.AddToTail(176);
		layout.m_UniformOffsets.AddToTail(192);
		layout.m_UniformOffsets.AddToTail(208);
		layout.m_UniformOffsets.AddToTail(224);
		layout.m_UniformOffsets.AddToTail(240);
		layout.m_UniformOffsets.AddToTail(256);
		layout.m_UniformOffsets.AddToTail(272);
		layout.m_UniformOffsets.AddToTail(288);
		layout.m_UniformOffsets.AddToTail(304);
		layout.m_UniformOffsets.AddToTail(320);
		layout.m_UniformOffsets.AddToTail(336);
		layout.m_UniformOffsets.AddToTail(352);
		layout.m_UniformOffsets.AddToTail(368);
		layout.m_UniformSizes.AddToTail(64);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_Binding = CF_BINDING_SCENE;
		layout.m_Size = sizeof(CfScene_t);

		return layout;
	}

	static UniformBlockLayout_t GetLightLayout()
	{
		UniformBlockLayout_t layout;
		layout.m_UniformNames.AddToTail("g_LightData");
		layout.m_UniformOffsets.AddToTail(0);
		layout.m_UniformSizes.AddToTail(CF_MAX_LIGHTS * 2 * sizeof(CVector4));
		layout.m_UniformNames.AddToTail("g_NumLights");
		layout.m_UniformOffsets.AddToTail(256);
		layout.m_UniformSizes.AddToTail(4);
		layout.m_UniformNames.AddToTail("g_IsAddPass");
		layout.m_UniformOffsets.AddToTail(260);
		layout.m_UniformSizes.AddToTail(4);
		layout.m_UniformNames.AddToTail("g_IBLLuminance");
		layout.m_UniformOffsets.AddToTail(264);
		layout.m_UniformSizes.AddToTail(4);
		static const char* s_SHNames[7] = {
			"g_SHAr",
			"g_SHAg",
			"g_SHAb",
			"g_SHBr",
			"g_SHBg",
			"g_SHBb",
			"g_SHC"
		};
		for (uint32 i = 0; i < 7; i++)
		{
			layout.m_UniformNames.AddToTail(s_SHNames[i]);
			layout.m_UniformOffsets.AddToTail(272 + i * sizeof(CVector4));
			layout.m_UniformSizes.AddToTail(sizeof(CVector4));
		}
		layout.m_UniformNames.AddToTail("g_SpecularAAParams");
		layout.m_UniformOffsets.AddToTail(384);
		layout.m_UniformSizes.AddToTail(sizeof(CVector4));
		layout.m_UniformNames.AddToTail("g_LightShadowData");
		layout.m_UniformOffsets.AddToTail(400);
		layout.m_UniformSizes.AddToTail(CF_MAX_LIGHTS * sizeof(CVector4));
		layout.m_Binding = CF_BINDING_LIGHTING;
		layout.m_Size = sizeof(CfLighting_t);

		return layout;
	}

	static UniformBlockLayout_t GetCameraLayout()
	{
		UniformBlockLayout_t layout;
		layout.m_UniformNames.AddToTail("g_CameraPos");
		layout.m_UniformNames.AddToTail("g_CameraRight");
		layout.m_UniformNames.AddToTail("g_CameraUp");
		layout.m_UniformNames.AddToTail("g_CameraForward");
		layout.m_UniformNames.AddToTail("g_TanHalfFOV");
		layout.m_UniformNames.AddToTail("g_AspectRatio");
		layout.m_UniformNames.AddToTail("g_CameraWorldXZ");
		layout.m_UniformNames.AddToTail("g_CameraClip");
		layout.m_UniformOffsets.AddToTail(0);
		layout.m_UniformOffsets.AddToTail(16);
		layout.m_UniformOffsets.AddToTail(32);
		layout.m_UniformOffsets.AddToTail(48);
		layout.m_UniformOffsets.AddToTail(64);
		layout.m_UniformOffsets.AddToTail(68);
		layout.m_UniformOffsets.AddToTail(72);
		layout.m_UniformOffsets.AddToTail(80);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(4);
		layout.m_UniformSizes.AddToTail(4);
		layout.m_UniformSizes.AddToTail(8);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_Binding = CF_BINDING_CAMERA;
		layout.m_Size = sizeof(CfCamera_t);

		return layout;
	}

	static UniformBlockLayout_t GetTerrainNodeLayout()
	{
		UniformBlockLayout_t layout;
		layout.m_UniformNames.AddToTail("g_TerrainBaseUV");
		layout.m_UniformNames.AddToTail("g_TerrainLayerScale");
		layout.m_UniformNames.AddToTail("g_TerrainLayerOffsetX");
		layout.m_UniformNames.AddToTail("g_TerrainLayerOffsetZ");
		layout.m_UniformOffsets.AddToTail(0);
		layout.m_UniformOffsets.AddToTail(16);
		layout.m_UniformOffsets.AddToTail(32);
		layout.m_UniformOffsets.AddToTail(48);
		layout.m_UniformOffsets.AddToTail(64);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_UniformSizes.AddToTail(16);
		layout.m_Binding = CF_BINDING_TERRAIN_NODE;
		layout.m_Size = sizeof(CfTerrainNode_t);

		return layout;
	}

	static UniformBlockLayout_t GetModelLayout()
	{
		UniformBlockLayout_t layout;
		layout.m_UniformNames.AddToTail("g_MVP");
		layout.m_UniformNames.AddToTail("g_Model");
		layout.m_UniformOffsets.AddToTail(0);
		layout.m_UniformOffsets.AddToTail(64);
		layout.m_UniformSizes.AddToTail(64);
		layout.m_UniformSizes.AddToTail(64);
		layout.m_Binding = CF_BINDING_MODEL;
		layout.m_Size = sizeof(CfModel_t);

		return layout;
	}

};

#endif // SHADER_TYPES_H