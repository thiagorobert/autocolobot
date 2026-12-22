/*
 * This file is part of the Colobot: Gold Edition source code
 * Copyright (C) 2001-2018, Daniel Roux, EPSITEC SA & TerranovaTeam
 * http://epsitec.ch; http://colobot.info; http://github.com/colobot
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see http://gnu.org/licenses
 */


#include "graphics/engine/terrain.h"

#include "app/app.h"

#include "common/image.h"
#include "common/logger.h"

#include "graphics/engine/engine.h"
#include "graphics/engine/look.h"
#include "graphics/engine/water.h"

#include "math/geometry.h"

#include <algorithm>
#include <sstream>

#include <SDL.h>


// Graphics module namespace
namespace Gfx
{


CTerrain::CTerrain()
{
    m_engine = CEngine::GetInstancePointer();
    m_water  = m_engine->GetWater();

    m_mosaicCount     = 20;
    m_brickCount      = 1 << 4;
    m_brickSize       = 10.0f;
    m_vision          = 200.0f;
    m_textureScale    = 0.01f;
    m_scaleRelief     = 1.0f;
    m_textureSubdivCount   = 1;
    m_depth           = 2;
    m_maxMaterialID   = 0;
    m_wind            = Math::Vector(0.0f, 0.0f, 0.0f);
    m_defaultHardness = 0.5f;
    m_useMaterials    = false;

    m_flyingMaxHeight = 0.0f;
    m_maxMaterialID = 0;
    m_materialAutoID = 0;
    m_materialPointCount = 0;

    FlushBuildingLevel();
    FlushFlyingLimit();
    FlushMaterials();
}

CTerrain::~CTerrain()
{
}

bool CTerrain::Generate(int mosaicCount, int brickCountPow2, float brickSize,
                        float vision, int depth, float hardness)
{
    m_mosaicCount   = mosaicCount;
    m_brickCount    = 1 << brickCountPow2;
    m_brickSize     = brickSize;
    m_vision        = vision;
    m_depth         = depth;
    m_defaultHardness   = hardness;

    m_engine->SetTerrainVision(vision);

    m_textureScale  = 1.0f / (m_brickCount*m_brickSize);
    m_textureSubdivCount = 1;

    m_useMaterials = false;

    int dim = 0;

    dim = (m_mosaicCount*m_brickCount+1)*(m_mosaicCount*m_brickCount+1);
    std::vector<float>(dim).swap(m_relief);

    dim = m_mosaicCount*m_textureSubdivCount*m_mosaicCount*m_textureSubdivCount;
    std::vector<int>(dim).swap(m_textures);

    dim = m_mosaicCount*m_mosaicCount;
    std::vector<int>(dim, -1).swap(m_objRanks);

    return true;
}


int CTerrain::GetMosaicCount()
{
    return m_mosaicCount;
}

int CTerrain::GetBrickCount()
{
    return m_brickCount;
}

float CTerrain::GetBrickSize()
{
    return m_brickSize;
}

float CTerrain::GetReliefScale()
{
    return m_scaleRelief;
}

bool CTerrain::InitTextures(const std::string& baseName, int* table, int dx, int dy)
{
    m_useMaterials = false;

    m_texBaseName = baseName;
    auto pos = baseName.rfind('.');
    if(pos < baseName.find_last_of('/')) pos = std::string::npos; // If last . is not a part of filename (some directory, possibly . or ..)

    if (pos == std::string::npos)
    {
        m_texBaseExt = ".png";
    }
    else
    {
        m_texBaseExt = m_texBaseName.substr(pos);
        m_texBaseName = m_texBaseName.substr(0, pos);
    }

    for (int y = 0; y < m_mosaicCount*m_textureSubdivCount; y++)
    {
        for (int x = 0; x < m_mosaicCount*m_textureSubdivCount; x++)
        {
            m_textures[x+y*m_mosaicCount] = table[(x%dx)+(y%dy)*dx];
        }
    }
    return true;
}


void CTerrain::FlushMaterials()
{
    m_materials.clear();
    m_maxMaterialID = 0;
    m_materialAutoID = 1000;
    FlushMaterialPoints();
}

void CTerrain::AddMaterial(int id, const std::string& texName, const Math::Point &uv,
                           int up, int right, int down, int left,
                           float hardness)
{
    InitMaterialPoints();

    if (id == 0)
        id = m_materialAutoID++;

    TerrainMaterial tm;
    tm.texName  = texName;
    tm.id       = id;
    tm.uv       = uv;
    tm.mat[0]   = up;
    tm.mat[1]   = right;
    tm.mat[2]   = down;
    tm.mat[3]   = left;
    tm.hardness = hardness;

    m_materials.push_back(tm);

    if (m_maxMaterialID < up+1   )  m_maxMaterialID = up+1;
    if (m_maxMaterialID < right+1)  m_maxMaterialID = right+1;
    if (m_maxMaterialID < down+1 )  m_maxMaterialID = down+1;
    if (m_maxMaterialID < left+1 )  m_maxMaterialID = left+1;

    m_useMaterials = true;
    m_textureSubdivCount = 4;
}


// values from original bitmap palette
const std::map<TerrainRes, Gfx::IntColor> RESOURCE_PALETTE = {
    {TR_STONE,   Gfx::IntColor(255,   0, 0)},
    {TR_URANIUM, Gfx::IntColor(255, 255, 0)},
    {TR_POWER,   Gfx::IntColor(  0, 255, 0)},
    {TR_KEY_A,   Gfx::IntColor(  0, 204, 0)},
    {TR_KEY_B,   Gfx::IntColor( 51, 204, 0)},
    {TR_KEY_C,   Gfx::IntColor(102, 204, 0)},
    {TR_KEY_D,   Gfx::IntColor(153, 204, 0)}
};

Gfx::IntColor ResourceToColor(TerrainRes res)
{
    return RESOURCE_PALETTE.at(res);
}

/**
 * The image must be 24 bits/pixel and grayscale and dx x dy in size
 * with dx = dy = (mosaic*brick)+1 */
bool CTerrain::LoadResources(const std::string& fileName)
{
    CImage img;

    if (! img.Load(fileName))
    {
        GetLogger()->Error("Cannot load resource file: '%s'\n", fileName.c_str());
        return false;
    }

    ImageData *data = img.GetData();

    int size = (m_mosaicCount*m_brickCount)+1;

    std::vector<unsigned char>(size*size).swap(m_resources);

    if ( (data->surface->w != size) || (data->surface->h != size) )
    {
        GetLogger()->Error("Invalid resource file! Expected %dx%d\n", size, size);
        return false;
    }

    for (int x = 0; x < size; ++x)
    {
        for (int y = 0; y < size; ++y)
        {
            Gfx::IntColor pixel = img.GetPixelInt(Math::IntPoint(x, size - y - 1));
            TerrainRes res = TR_NULL;

            for (const auto& it : RESOURCE_PALETTE)
            {
                if (pixel.r == it.second.r && pixel.g == it.second.g && pixel.b == it.second.b)
                    res = it.first;
            }

            m_resources[x+size*y] = static_cast<unsigned char>(res);
        }
    }

    return true;
}

TerrainRes CTerrain::GetResource(const Math::Vector &pos)
{
    if (m_resources.empty())
        return TR_NULL;

    int x = static_cast<int>((pos.x + (m_mosaicCount*m_brickCount*m_brickSize)/2.0f)/m_brickSize);
    int y = static_cast<int>((pos.z + (m_mosaicCount*m_brickCount*m_brickSize)/2.0f)/m_brickSize);

    if ( x < 0 || x > m_mosaicCount*m_brickCount ||
         y < 0 || y > m_mosaicCount*m_brickCount )
        return TR_NULL;

    int size = (m_mosaicCount*m_brickCount)+1;

    return static_cast<TerrainRes>( m_resources[x+size*y] );
}

void CTerrain::FlushRelief()
{
    m_relief.clear();
    m_resources.clear();
    m_textures.clear();

    for (int objRank : m_objRanks)
    {
        if (objRank == -1)
            continue;

        int baseObjRank = m_engine->GetObjectBaseRank(objRank);

        if (baseObjRank != -1)
            m_engine->DeleteBaseObject(baseObjRank);

        m_engine->DeleteObject(objRank);
    }

    m_objRanks.clear();

    for (int objRank : m_acBlockRanks)      // Autocolobot: the far blocks
    {
        if (objRank == -1)
            continue;

        int baseObjRank = m_engine->GetObjectBaseRank(objRank);

        if (baseObjRank != -1)
            m_engine->DeleteBaseObject(baseObjRank);

        m_engine->DeleteObject(objRank);
    }
    m_acBlockRanks.clear();
    m_engine->AcTerrainBlocksClear();

    for (int objRank : m_acSkirtRanks)      // Autocolobot: the rim's outer flank
    {
        int baseObjRank = m_engine->GetObjectBaseRank(objRank);
        if (baseObjRank != -1)
            m_engine->DeleteBaseObject(baseObjRank);
        m_engine->DeleteObject(objRank);
    }
    m_acSkirtRanks.clear();
}

/**
 * The image must be 24 bits/pixel and dx x dy in size
 * with dx = dy = (mosaic*brick)+1 */
bool CTerrain::LoadRelief(const std::string &fileName, float scaleRelief,
                          bool adjustBorder)
{
    m_scaleRelief = scaleRelief;
    m_acReliefName = fileName;

    CImage img;

    if (! img.Load(fileName))
    {
        GetLogger()->Error("Could not load relief file: '%s'!\n", fileName.c_str());
        return false;
    }

    ImageData *data = img.GetData();

    int size = (m_mosaicCount*m_brickCount)+1;
    GetLogger()->Debug("Expected relief size for current terrain configuration is %dx%d\n", size, size);

    if ( (data->surface->w != size) || (data->surface->h != size) )
    {
        GetLogger()->Error("Invalid relief file! Expected %dx%d\n", size, size);
        return false;
    }

    float limit = 0.9f;
    for (int y = 0; y < size; y++)
    {
        for (int x = 0; x < size; x++)
        {
            Gfx::IntColor color = img.GetPixelInt(Math::IntPoint(x, size - y - 1));

            float avg = (color.r + color.g + color.b) / 3.0f; // to be sure it is grayscale
            float level = (255.0f - avg) * scaleRelief;

            float dist = Math::Max(fabs(static_cast<float>(x-size/2)),
                                   fabs(static_cast<float>(y-size/2)));
            dist = dist/ static_cast<float>(size / 2);
            if (dist > limit && adjustBorder)
            {
                dist = (dist-limit)/(1.0f-limit);  // 0..1
                if (dist > 1.0f) dist = 1.0f;
                float border = 300.0f+Math::Rand()*20.0f;
                level = level+dist*(border-level);
            }

            m_relief[x+y*size] = level;
        }
    }

    return true;
}

bool CTerrain::RandomizeRelief()
{
    // Perlin noise
    // Based on Python implementation by Marek Rogalski (mafik)
    // http://amt2014.pl/archiwum/perlin.py

    int size = (m_mosaicCount*m_brickCount)+1;
    const int octaveCount = 6;

    std::unique_ptr<float[]> octaves[octaveCount];
    for(int i = 0; i < octaveCount; i++)
    {
        int pxCount = static_cast<int>(pow(2, (i+1)*2));
        octaves[i] = MakeUniqueArray<float>(pxCount);
        for(int j = 0; j < pxCount; j++)
        {
            octaves[i][j] = Math::Rand();
        }
    }

    for(int y2 = 0; y2 < size; y2++)
    {
        float y = static_cast<float>(y2) / size;
        for(int x2 = 0; x2 < size; x2++)
        {
            float x = static_cast<float>(x2) / size;

            float value = 0;
            for(int i = 0; i < octaveCount; i++)
            {
                int octaveSize = sqrt(static_cast<int>(pow(2, (i+1)*2)));
                double xi, yi, a, b;
                a = modf(x * (octaveSize-1), &xi);
                b = modf(y * (octaveSize-1), &yi);

                float lg = octaves[i][static_cast<int>(yi * octaveSize + xi)];
                float pg = octaves[i][static_cast<int>(yi * octaveSize + xi + 1)];
                float ld = octaves[i][static_cast<int>((yi+1) * octaveSize + xi)];
                float pd = octaves[i][static_cast<int>((yi+1) * octaveSize + xi + 1)];

                float g = pg * a + lg * (1-a);
                float d = pd * a + ld * (1-a);
                float res = d * b + g * (1-b);
                value += res;
            }

            value /= octaveCount;

            m_relief[x2+y2*size] = value * 255.0f;
        }
    }
    return true;
}

bool CTerrain::AddReliefPoint(Math::Vector pos, float scaleRelief)
{
    float dim = (m_mosaicCount*m_brickCount*m_brickSize)/2.0f;
    int size = (m_mosaicCount*m_brickCount)+1;

    pos.x = (pos.x+dim)/m_brickSize;
    pos.z = (pos.z+dim)/m_brickSize;

    int x = static_cast<int>(pos.x);
    int y = static_cast<int>(pos.z);

    if ( x < 0 || x >= size ||
         y < 0 || y >= size )  return false;

    if (m_relief[x+y*size] < pos.y*scaleRelief)
        m_relief[x+y*size] = pos.y*scaleRelief;

    return true;
}

void CTerrain::AdjustRelief()
{
    if (m_depth == 1) return;

    int ii = m_mosaicCount*m_brickCount+1;
    int b = 1 << (m_depth-1);

    for (int y = 0; y < m_mosaicCount*m_brickCount; y += b)
    {
        for (int x = 0; x < m_mosaicCount*m_brickCount; x += b)
        {
            int xx = 0;
            int yy = 0;
            if ((y+yy)%m_brickCount == 0)
            {
                float level1 = m_relief[(x+0)+(y+yy)*ii];
                float level2 = m_relief[(x+b)+(y+yy)*ii];
                for (xx = 1; xx < b; xx++)
                {
                    m_relief[(x+xx)+(y+yy)*ii] = ((level2-level1)/b)*xx+level1;
                }
            }

            yy = b;
            if ((y+yy)%m_brickCount == 0)
            {
                float level1 = m_relief[(x+0)+(y+yy)*ii];
                float level2 = m_relief[(x+b)+(y+yy)*ii];
                for (xx = 1; xx < b; xx++)
                {
                    m_relief[(x+xx)+(y+yy)*ii] = ((level2-level1)/b)*xx+level1;
                }
            }

            xx = 0;
            if ((x+xx)%m_brickCount == 0)
            {
                float level1 = m_relief[(x+xx)+(y+0)*ii];
                float level2 = m_relief[(x+xx)+(y+b)*ii];
                for (yy = 1; yy < b; yy++)
                {
                    m_relief[(x+xx)+(y+yy)*ii] = ((level2-level1)/b)*yy+level1;
                }
            }

            xx = b;
            if ((x+xx)%m_brickCount == 0)
            {
                float level1 = m_relief[(x+xx)+(y+0)*ii];
                float level2 = m_relief[(x+xx)+(y+b)*ii];
                for (yy = 1; yy < b; yy++)
                {
                    m_relief[(x+xx)+(y+yy)*ii] = ((level2-level1)/b)*yy+level1;
                }
            }
        }
    }
}

Math::Vector CTerrain::GetVector(int x, int y)
{
    Math::Vector p;
    p.x = x*m_brickSize - (m_mosaicCount*m_brickCount*m_brickSize) / 2.0;
    p.z = y*m_brickSize - (m_mosaicCount*m_brickCount*m_brickSize) / 2.0;

    if ( !m_relief.empty()                         &&
         x >= 0 && x <= m_mosaicCount*m_brickCount &&
         y >= 0 && y <= m_mosaicCount*m_brickCount )
    {
        p.y = m_relief[x+y*(m_mosaicCount*m_brickCount+1)];
    }
    else
    {
        p.y = 0.0f;
    }

    return p;
}

/** Calculates an averaged normal, taking into account the six adjacent triangles:

\verbatim
  ^ y
  |
  b---c---+
  |\  |\  |
  |  \|  \|
  a---o---d
  |\  |\  |
  |  \|  \|
  +---f---e--> x
\endverbatim */
VertexTex2 CTerrain::GetVertex(int x, int y, int step)
{
    VertexTex2 v;

    Math::Vector o = AcRenderVector(x, y);
    v.coord = o;

    Math::Vector a = AcRenderVector(x-step, y     );
    Math::Vector b = AcRenderVector(x-step, y+step);
    Math::Vector c = AcRenderVector(x,      y+step);
    Math::Vector d = AcRenderVector(x+step, y     );
    Math::Vector e = AcRenderVector(x+step, y-step);
    Math::Vector f = AcRenderVector(x,      y-step);

    Math::Vector s(0.0f, 0.0f, 0.0f);

    if (x-step >= 0 && y+step <= m_mosaicCount*m_brickCount+1)
    {
        s += Math::NormalToPlane(b,a,o);
        s += Math::NormalToPlane(c,b,o);
    }

    if (x+step <= m_mosaicCount*m_brickCount+1 && y+step <= m_mosaicCount*m_brickCount+1)
        s += Math::NormalToPlane(d,c,o);

    if (x+step <= m_mosaicCount*m_brickCount+1 && y-step >= 0)
    {
        s += Math::NormalToPlane(e,d,o);
        s += Math::NormalToPlane(f,e,o);
    }

    if (x-step >= 0 && y-step >= 0)
        s += Math::NormalToPlane(a,f,o);

    s = Normalize(s);
    v.normal = s;

    int brick = m_brickCount/m_textureSubdivCount;
    Math::Vector oo = GetVector((x/brick)*brick, (y/brick)*brick);
    o  = GetVector(x, y);
    v.texCoord.x =        (o.x-oo.x)*m_textureScale*m_textureSubdivCount;
    v.texCoord.y = 1.0f - (o.z-oo.z)*m_textureScale*m_textureSubdivCount;

    v.texCoord2 = v.texCoord;

    return v;
}

/** The origin of mosaic is its center.
\verbatim
  ^ z
  |
  |  2---4---6--
  |  |\  |\  |\
  |  |  \|  \|
  |  1---3---5--- ...
  |
  +-------------------> x
\endverbatim */
// Autocolobot perf (web): what a far terrain block collects from its patches: one strip per pair of textures, in
// the block's own coordinates
struct CTerrain::AcBlockSink
{
    Math::Vector origin;
    std::vector<std::pair<std::pair<std::string, std::string>, EngineBaseObjDataTier>> perTexture;
};

bool CTerrain::CreateMosaic(int ox, int oy, int step, int objRank,
                            const Material &mat)
{
    int baseObjRank = m_acSink != nullptr ? -1 : m_engine->GetObjectBaseRank(objRank);
    if (baseObjRank == -1 && m_acSink == nullptr)
    {
        baseObjRank = m_engine->CreateBaseObject();
        m_engine->SetObjectBaseRank(objRank, baseObjRank);
    }

    std::string texName1;
    std::string texName2;

    if ( step == 1 )
    {
        int i = (ox/5) + (oy/5)*(m_mosaicCount/5);
        std::stringstream s;
        s << "shadow";
        s.width(2);
        s.fill('0');
        s << i;
        s << ".png";
        texName2 = s.str();
    }

    int brick = m_brickCount/m_textureSubdivCount;

    VertexTex2 o = GetVertex(ox*m_brickCount+m_brickCount/2, oy*m_brickCount+m_brickCount/2, step);
    int total = ((brick/step)+1)*2;

    float pixel = 1.0f/256.0f;  // 1 pixel cover (*)
    float dp = 1.0f/512.0f;

    Math::Point uv;

#ifdef __EMSCRIPTEN__
    // Autocolobot web (2026-12-21): the squares of this patch that share their textures also go into one strip
    // (joined the same way; every square's strip has an even vertex count). A texture square is 2 x 2 bricks on the
    // maps that use terrain materials, so the per-square strips were still ~1,700 of the duel's ~1,900 draws per
    // frame, each 12 triangles: what a software renderer and a slow CPU pay for is the calls, not the triangles.
    std::vector<std::pair<std::pair<std::string, std::string>, EngineBaseObjDataTier>> perTexture;
#endif

    for (int my = 0; my < m_textureSubdivCount; my++)
    {
        for (int mx = 0; mx < m_textureSubdivCount; mx++)
        {
            if (m_useMaterials)
            {
                int xx = ox*m_brickCount + mx*(m_brickCount/m_textureSubdivCount);
                int yy = oy*m_brickCount + my*(m_brickCount/m_textureSubdivCount);
                GetTexture(xx, yy, texName1, uv);
            }
            else
            {
                int i = (ox*m_textureSubdivCount+mx)+(oy*m_textureSubdivCount+my)*m_mosaicCount;
                std::stringstream s;
                s << m_texBaseName;
                s.width(3);
                s.fill('0');
                s << m_textures[i];
                s << m_texBaseExt;
                texName1 = s.str();
            }

#ifdef __EMSCRIPTEN__
            // Autocolobot web: one triangle strip per texture square instead of one per row, the
            // rows joined by degenerate triangles (each row has an even vertex count, so the two
            // repeated vertices keep the winding). Same triangles, ~brick/step times fewer draw
            // calls; terrain rows were ~90% of the ~6,000 WebGL draws per frame. Original: one
            // AddBaseObjQuick() per row, as natively.
            EngineBaseObjDataTier merged;
#endif
            for (int y = 0; y < brick; y += step)
            {
                EngineBaseObjDataTier buffer;
                buffer.vertices.reserve(total);

                buffer.type = ENG_TRIANGLE_TYPE_SURFACE;
                buffer.material = mat;

                buffer.state = ENG_RSTATE_WRAP;

                buffer.state |= ENG_RSTATE_SECOND;
                if (step == 1)
                    buffer.state |= ENG_RSTATE_DUAL_BLACK;

                for (int x = 0; x <= brick; x += step)
                {
                    VertexTex2 p1 = GetVertex(ox*m_brickCount+mx*brick+x, oy*m_brickCount+my*brick+y+0   , step);
                    VertexTex2 p2 = GetVertex(ox*m_brickCount+mx*brick+x, oy*m_brickCount+my*brick+y+step, step);
                    p1.coord.x -= o.coord.x;  p1.coord.z -= o.coord.z;
                    p2.coord.x -= o.coord.x;  p2.coord.z -= o.coord.z;

                    // TODO: Find portable solution
                    //float offset = 0.5f / 256.0f;      // Direct3D
                    float offset = 0.0f;                 // OpenGL

                    if (x == 0)
                    {
                        p1.texCoord.x = 0.0f + offset;
                        p2.texCoord.x = 0.0f + offset;
                    }
                    if (x == brick)
                    {
                        p1.texCoord.x = 1.0f - offset;
                        p2.texCoord.x = 1.0f - offset;
                    }
                    if (y == 0)
                        p1.texCoord.y = 1.0f - offset;

                    if (y == brick - step)
                        p2.texCoord.y = 0.0f + offset;

                    if (m_useMaterials)
                    {
                        p1.texCoord.x /= m_textureSubdivCount;  // 0..1 -> 0..0.25
                        p1.texCoord.y /= m_textureSubdivCount;
                        p2.texCoord.x /= m_textureSubdivCount;
                        p2.texCoord.y /= m_textureSubdivCount;

                        if (x == 0)
                        {
                            p1.texCoord.x = 0.0f+dp;
                            p2.texCoord.x = 0.0f+dp;
                        }
                        if (x == brick)
                        {
                            p1.texCoord.x = (1.0f/m_textureSubdivCount)-dp;
                            p2.texCoord.x = (1.0f/m_textureSubdivCount)-dp;
                        }
                        if (y == 0)
                            p1.texCoord.y = (1.0f/m_textureSubdivCount)-dp;

                        if (y == brick - step)
                            p2.texCoord.y = 0.0f+dp;

                        p1.texCoord.x += uv.x;
                        p1.texCoord.y += uv.y;
                        p2.texCoord.x += uv.x;
                        p2.texCoord.y += uv.y;
                    }

                    int xx = mx*(m_brickCount/m_textureSubdivCount) + x;
                    int yy = my*(m_brickCount/m_textureSubdivCount) + y;
                    p1.texCoord2.x = (static_cast<float>(ox%5)*m_brickCount+xx+0.0f)/(m_brickCount*5);
                    p1.texCoord2.y = (static_cast<float>(oy%5)*m_brickCount+yy+0.0f)/(m_brickCount*5);
                    p2.texCoord2.x = (static_cast<float>(ox%5)*m_brickCount+xx+0.0f)/(m_brickCount*5);
                    p2.texCoord2.y = (static_cast<float>(oy%5)*m_brickCount+yy+1.0f)/(m_brickCount*5);

// Correction for 1 pixel cover
// There is 1 pixel cover around each of the 16 surfaces:
//
//  |<--------------256-------------->|
//  |   |<----------254---------->|   |
//  |---|---|---|-- ... --|---|---|---|
//    |  0.0                   1.0  |
//    |   |                     |   |
//   0.0 min                   max 1.0
//
// The uv coordinates used for texturing are between min and max (instead of 0 and 1)
// This allows to exclude the pixels situated in a margin of a pixel around the surface

                    p1.texCoord2.x = (p1.texCoord2.x+pixel)*(1.0f-pixel)/(1.0f+pixel);
                    p1.texCoord2.y = (p1.texCoord2.y+pixel)*(1.0f-pixel)/(1.0f+pixel);
                    p2.texCoord2.x = (p2.texCoord2.x+pixel)*(1.0f-pixel)/(1.0f+pixel);
                    p2.texCoord2.y = (p2.texCoord2.y+pixel)*(1.0f-pixel)/(1.0f+pixel);


                    buffer.vertices.push_back(p1);
                    buffer.vertices.push_back(p2);
                }

#ifdef __EMSCRIPTEN__
                if (merged.vertices.empty())
                {
                    merged = buffer;
                    merged.vertices.reserve(total * (brick / step) + 2 * (brick / step));
                }
                else
                {
                    merged.vertices.push_back(merged.vertices.back());
                    merged.vertices.push_back(buffer.vertices.front());
                    merged.vertices.insert(merged.vertices.end(), buffer.vertices.begin(), buffer.vertices.end());
                }
#else
                m_engine->AddBaseObjQuick(baseObjRank, buffer, texName1, texName2, true);
#endif
            }
#ifdef __EMSCRIPTEN__
            if (!merged.vertices.empty())
            {
                auto key = std::make_pair(texName1, texName2);
                auto it = perTexture.begin();
                while (it != perTexture.end() && it->first != key) ++it;
                if (it == perTexture.end())
                    perTexture.emplace_back(key, std::move(merged));
                else
                {
                    auto& all = it->second.vertices;
                    all.push_back(all.back());
                    all.push_back(merged.vertices.front());
                    all.insert(all.end(), merged.vertices.begin(), merged.vertices.end());
                }
            }
#endif
        }
    }
#ifdef __EMSCRIPTEN__
    if (m_acSink != nullptr)
    {
        // into the block being built: the patch's strips, moved to the block's origin and joined to the block's
        // strip of the same textures (two repeated vertices, as above)
        const float dx = o.coord.x - m_acSink->origin.x, dz = o.coord.z - m_acSink->origin.z;
        for (auto& t : perTexture)
        {
            for (auto& v : t.second.vertices) { v.coord.x += dx; v.coord.z += dz; }
            auto it = m_acSink->perTexture.begin();
            while (it != m_acSink->perTexture.end() && it->first != t.first) ++it;
            if (it == m_acSink->perTexture.end())
                m_acSink->perTexture.emplace_back(t.first, std::move(t.second));
            else
            {
                auto& all = it->second.vertices;
                all.push_back(all.back());
                all.push_back(t.second.vertices.front());
                all.insert(all.end(), t.second.vertices.begin(), t.second.vertices.end());
            }
        }
        return true;
    }
    for (auto& t : perTexture)
        m_engine->AddBaseObjQuick(baseObjRank, t.second, t.first.first, t.first.second, true);
#endif

    Math::Matrix transform;
    transform.LoadIdentity();
    transform.Set(1, 4, o.coord.x);
    transform.Set(3, 4, o.coord.z);
    m_engine->SetObjectTransform(objRank, transform);

    return true;
}

CTerrain::TerrainMaterial* CTerrain::FindMaterial(int id)
{
    for (int i = 0; i < static_cast<int>( m_materials.size() ); i++)
    {
        if (id == m_materials[i].id)
            return &m_materials[i];
    }

    return nullptr;
}

void CTerrain::GetTexture(int x, int y, std::string& name, Math::Point &uv)
{
    x /= m_brickCount/m_textureSubdivCount;
    y /= m_brickCount/m_textureSubdivCount;

    TerrainMaterial* tm = FindMaterial(m_materialPoints[x+y*m_materialPointCount].id);
    if (tm == nullptr)
    {
        name = "";
        uv = Math::Point(0.0f, 0.0f);
    }
    else
    {
        name = tm->texName;
        uv = tm->uv;
    }
}

float CTerrain::GetHeight(int x, int y)
{
    int size = (m_mosaicCount*m_brickCount+1);

    if (x <  0   )  x = 0;
    if (x >= size)  x = size-1;
    if (y <  0   )  y = 0;
    if (y >= size)  y = size-1;

    return m_relief[x+y*size];
}

bool CTerrain::CheckMaterialPoint(int x, int y, float min, float max, float slope)
{
    float hc = GetHeight(x, y);
    float h[4] =
    {
        GetHeight(x+0, y+1),
        GetHeight(x+1, y+0),
        GetHeight(x+0, y-1),
        GetHeight(x-1, y+0)
    };

    if (hc < min || hc > max)
        return false;

    if (slope == 0.0f)
        return true;

    if (slope > 0.0f)
    {
        for (int i = 0; i < 4; i++)
        {
            if (fabs(hc - h[i]) >= slope)
                return false;
        }
        return true;
    }

    if (slope < 0.0f)
    {
        for (int i = 0; i < 4; i++)
        {
            if (fabs(hc - h[i]) < -slope)
                return false;
        }
        return true;
    }

    return false;
}

int CTerrain::FindMaterialByNeighbors(char *mat)
{
    for (int i = 0; i < static_cast<int>( m_materials.size() ); i++)
    {
        if ( m_materials[i].mat[0] == mat[0] &&
             m_materials[i].mat[1] == mat[1] &&
             m_materials[i].mat[2] == mat[2] &&
             m_materials[i].mat[3] == mat[3] )  return i;
    }

    return -1;
}

void CTerrain::SetMaterialPoint(int x, int y, int id, char *mat)
{
    TerrainMaterial* tm = FindMaterial(id);
    if (tm == nullptr)  return;

    if ( tm->mat[0] != mat[0] ||
         tm->mat[1] != mat[1] ||
         tm->mat[2] != mat[2] ||
         tm->mat[3] != mat[3] )  // id incompatible with mat?
    {
        int ii = FindMaterialByNeighbors(mat);
        if (ii == -1)  return;
        id = m_materials[ii].id;  // looking for a id compatible with mat
    }

    // Changes the point
    m_materialPoints[x+y*m_materialPointCount].id     = id;
    m_materialPoints[x+y*m_materialPointCount].mat[0] = mat[0];
    m_materialPoints[x+y*m_materialPointCount].mat[1] = mat[1];
    m_materialPoints[x+y*m_materialPointCount].mat[2] = mat[2];
    m_materialPoints[x+y*m_materialPointCount].mat[3] = mat[3];

    // Changes the lower neighbor
    if ( (x+0) >= 0 && (x+0) < m_materialPointCount &&
         (y-1) >= 0 && (y-1) < m_materialPointCount )
    {
        int i = (x+0)+(y-1)*m_materialPointCount;
        if (m_materialPoints[i].mat[0] != mat[2])
        {
            m_materialPoints[i].mat[0] = mat[2];
            int ii = FindMaterialByNeighbors(m_materialPoints[i].mat);
            if (ii != -1)
                m_materialPoints[i].id = m_materials[ii].id;
        }
    }

    // Modifies the left neighbor
    if ( (x-1) >= 0 && (x-1) < m_materialPointCount &&
         (y+0) >= 0 && (y+0) < m_materialPointCount )
    {
        int i = (x-1)+(y+0)*m_materialPointCount;
        if (m_materialPoints[i].mat[1] != mat[3])
        {
            m_materialPoints[i].mat[1] = mat[3];
            int ii = FindMaterialByNeighbors(m_materialPoints[i].mat);
            if (ii != -1)
                m_materialPoints[i].id = m_materials[ii].id;
        }
    }

    // Changes the upper neighbor
    if ( (x+0) >= 0 && (x+0) < m_materialPointCount &&
         (y+1) >= 0 && (y+1) < m_materialPointCount )
    {
        int i = (x+0)+(y+1)*m_materialPointCount;
        if (m_materialPoints[i].mat[2] != mat[0])
        {
            m_materialPoints[i].mat[2] = mat[0];
            int ii = FindMaterialByNeighbors(m_materialPoints[i].mat);
            if (ii != -1)
                m_materialPoints[i].id = m_materials[ii].id;
        }
    }

    // Changes the right neighbor
    if ( (x+1) >= 0 && (x+1) < m_materialPointCount &&
         (y+0) >= 0 && (y+0) < m_materialPointCount )
    {
        int i = (x+1)+(y+0)*m_materialPointCount;
        if ( m_materialPoints[i].mat[3] != mat[1] )
        {
            m_materialPoints[i].mat[3] = mat[1];
            int ii = FindMaterialByNeighbors(m_materialPoints[i].mat);
            if (ii != -1)
                m_materialPoints[i].id = m_materials[ii].id;
        }
    }
}

bool CTerrain::CondChangeMaterialPoint(int x, int y, int id, char *mat)
{
    char test[4];

    // Compatible with lower neighbor?
    if ( x+0 >= 0 && x+0 < m_materialPointCount &&
         y-1 >= 0 && y-1 < m_materialPointCount )
    {
        test[0] = mat[2];
        test[1] = m_materialPoints[(x+0)+(y-1)*m_materialPointCount].mat[1];
        test[2] = m_materialPoints[(x+0)+(y-1)*m_materialPointCount].mat[2];
        test[3] = m_materialPoints[(x+0)+(y-1)*m_materialPointCount].mat[3];

        if ( FindMaterialByNeighbors(test) == -1 )  return false;
    }

    // Compatible with left neighbor?
    if ( x-1 >= 0 && x-1 < m_materialPointCount &&
         y+0 >= 0 && y+0 < m_materialPointCount )
    {
        test[0] = m_materialPoints[(x-1)+(y+0)*m_materialPointCount].mat[0];
        test[1] = mat[3];
        test[2] = m_materialPoints[(x-1)+(y+0)*m_materialPointCount].mat[2];
        test[3] = m_materialPoints[(x-1)+(y+0)*m_materialPointCount].mat[3];

        if ( FindMaterialByNeighbors(test) == -1 )  return false;
    }

    // Compatible with upper neighbor?
    if ( x+0 >= 0 && x+0 < m_materialPointCount &&
         y+1 >= 0 && y+1 < m_materialPointCount )
    {
        test[0] = m_materialPoints[(x+0)+(y+1)*m_materialPointCount].mat[0];
        test[1] = m_materialPoints[(x+0)+(y+1)*m_materialPointCount].mat[1];
        test[2] = mat[0];
        test[3] = m_materialPoints[(x+0)+(y+1)*m_materialPointCount].mat[3];

        if ( FindMaterialByNeighbors(test) == -1 )  return false;
    }

    // Compatible with right neighbor?
    if ( x+1 >= 0 && x+1 < m_materialPointCount &&
         y+0 >= 0 && y+0 < m_materialPointCount )
    {
        test[0] = m_materialPoints[(x+1)+(y+0)*m_materialPointCount].mat[0];
        test[1] = m_materialPoints[(x+1)+(y+0)*m_materialPointCount].mat[1];
        test[2] = m_materialPoints[(x+1)+(y+0)*m_materialPointCount].mat[2];
        test[3] = mat[1];

        if ( FindMaterialByNeighbors(test) == -1 )  return false;
    }

    SetMaterialPoint(x, y, id, mat);  // puts the point
    return true;
}

bool CTerrain::ChangeMaterialPoint(int x, int y, int id)
{
    char mat[4];

    x /= m_brickCount/m_textureSubdivCount;
    y /= m_brickCount/m_textureSubdivCount;

    if ( x < 0 || x >= m_materialPointCount ||
         y < 0 || y >= m_materialPointCount )  return false;

    TerrainMaterial* tm = FindMaterial(id);
    if (tm == nullptr)  return false;

    // Tries without changing neighbors.
    if ( CondChangeMaterialPoint(x, y, id, tm->mat) )  return true;

    // Tries changing a single neighbor (4x).
    for (int up = 0; up < m_maxMaterialID; up++)
    {
        mat[0] = up;
        mat[1] = tm->mat[1];
        mat[2] = tm->mat[2];
        mat[3] = tm->mat[3];

        if (CondChangeMaterialPoint(x, y, id, mat))  return true;
    }

    for (int right = 0; right < m_maxMaterialID; right++)
    {
        mat[0] = tm->mat[0];
        mat[1] = right;
        mat[2] = tm->mat[2];
        mat[3] = tm->mat[3];

        if (CondChangeMaterialPoint(x, y, id, mat)) return true;
    }

    for (int down = 0; down < m_maxMaterialID; down++)
    {
        mat[0] = tm->mat[0];
        mat[1] = tm->mat[1];
        mat[2] = down;
        mat[3] = tm->mat[3];

        if (CondChangeMaterialPoint(x, y, id, mat)) return true;
    }

    for (int left = 0; left < m_maxMaterialID; left++)
    {
        mat[0] = tm->mat[0];
        mat[1] = tm->mat[1];
        mat[2] = tm->mat[2];
        mat[3] = left;

        if (CondChangeMaterialPoint(x, y, id, mat)) return true;
    }

    // Tries changing two neighbors (6x).
    for (int up = 0; up < m_maxMaterialID; up++)
    {
        for (int down = 0; down < m_maxMaterialID; down++)
        {
            mat[0] = up;
            mat[1] = tm->mat[1];
            mat[2] = down;
            mat[3] = tm->mat[3];

            if (CondChangeMaterialPoint(x, y, id, mat)) return true;
        }
    }

    for (int right = 0; right < m_maxMaterialID; right++)
    {
        for (int left = 0; left < m_maxMaterialID; left++)
        {
            mat[0] = tm->mat[0];
            mat[1] = right;
            mat[2] = tm->mat[2];
            mat[3] = left;

            if (CondChangeMaterialPoint(x, y, id, mat)) return true;
        }
    }

    for (int up = 0; up < m_maxMaterialID; up++)
    {
        for (int right = 0; right < m_maxMaterialID; right++)
        {
            mat[0] = up;
            mat[1] = right;
            mat[2] = tm->mat[2];
            mat[3] = tm->mat[3];

            if (CondChangeMaterialPoint(x, y, id, mat)) return true;
        }
    }

    for (int right = 0; right < m_maxMaterialID; right++)
    {
        for (int down = 0; down < m_maxMaterialID; down++)
        {
            mat[0] = tm->mat[0];
            mat[1] = right;
            mat[2] = down;
            mat[3] = tm->mat[3];

            if (CondChangeMaterialPoint(x, y, id, mat)) return true;
        }
    }

    for (int down = 0; down < m_maxMaterialID; down++)
    {
        for (int left = 0; left < m_maxMaterialID; left++)
        {
            mat[0] = tm->mat[0];
            mat[1] = tm->mat[1];
            mat[2] = down;
            mat[3] = left;

            if (CondChangeMaterialPoint(x, y, id, mat)) return true;
        }
    }

    for (int up = 0; up < m_maxMaterialID; up++)
    {
        for (int left = 0; left < m_maxMaterialID; left++)
        {
            mat[0] = up;
            mat[1] = tm->mat[1];
            mat[2] = tm->mat[2];
            mat[3] = left;

            if (CondChangeMaterialPoint(x, y, id, mat)) return true;
        }
    }

    // Tries changing all the neighbors.
    for (int up = 0; up < m_maxMaterialID; up++)
    {
        for (int right = 0; right < m_maxMaterialID; right++)
        {
            for (int down = 0; down < m_maxMaterialID; down++)
            {
                for (int left = 0; left < m_maxMaterialID; left++)
                {
                    mat[0] = up;
                    mat[1] = right;
                    mat[2] = down;
                    mat[3] = left;

                    if (CondChangeMaterialPoint(x, y, id, mat)) return true;
                }
            }
        }
    }

    GetLogger()->Error("AddMaterialPoint error\n");
    return false;
}

bool CTerrain::InitMaterials(int id)
{
    TerrainMaterial* tm = FindMaterial(id);
    if (tm == nullptr) return false;

    for (int i = 0; i < m_materialPointCount*m_materialPointCount; i++)
    {
        m_materialPoints[i].id = id;

        for (int j = 0; j < 4; j++)
            m_materialPoints[i].mat[j] = tm->mat[j];
    }

    return true;
}

bool CTerrain::GenerateMaterials(int *id, float min, float max,
                                 float slope, float freq,
                                 Math::Vector center, float radius)
{
    static char random[100] =
    {
        84,25,12, 6,34,52,85,38,97,16,
        21,31,65,19,62,40,72,22,48,61,
        56,47, 8,53,73,77, 4,91,26,88,
        76, 1,44,93,39,11,71,17,98,95,
        88,83,18,30, 3,57,28,49,74, 9,
        32,13,96,66,15,70,36,10,59,94,
        45,86, 2,29,63,42,51, 0,79,27,
        54, 7,20,69,89,23,64,43,81,92,
        90,33,46,14,67,35,50, 5,87,60,
        68,55,24,78,41,75,58,80,37,82,
    };

    TerrainMaterial* tm = nullptr;

    int i = 0;
    while (id[i] != 0)
    {
        tm = FindMaterial(id[i++]);
        if (tm == nullptr) return false;
    }
    int numID = i;

    int group = m_brickCount / m_textureSubdivCount;

    if (radius > 0.0f && radius < 5.0f)  // just a square?
    {
        float dim = (m_mosaicCount*m_brickCount*m_brickSize)/2.0f;

        int xx = static_cast<int>((center.x+dim)/m_brickSize);
        int yy = static_cast<int>((center.z+dim)/m_brickSize);

        int x = xx/group;
        int y = yy/group;

        tm = FindMaterial(id[0]);
        if (tm != nullptr)
            SetMaterialPoint(x, y, id[0], tm->mat);  // puts the point
    }
    else
    {
        for (int y = 0; y < m_materialPointCount; y++)
        {
            for (int x = 0; x < m_materialPointCount; x++)
            {
                if (radius != 0.0f)
                {
                    Math::Vector pos;
                    pos.x = (static_cast<float>(x)-m_materialPointCount/2.0f)*group*m_brickSize;
                    pos.z = (static_cast<float>(y)-m_materialPointCount/2.0f)*group*m_brickSize;
                    if (Math::DistanceProjected(pos, center) > radius) continue;
                }

                if (freq < 100.0f)
                {
                    int rnd = random[(x%10)+(y%10)*10];
                    if ( static_cast<float>(rnd) > freq )  continue;
                }

                int xx = x*group + group/2;
                int yy = y*group + group/2;

                if (CheckMaterialPoint(xx, yy, min, max, slope))
                {
                    int rnd = random[(x%10)+(y%10)*10];
                    int ii = rnd % numID;
                    ChangeMaterialPoint(xx, yy, id[ii]);
                }
            }
        }
    }

    return true;
}

void CTerrain::InitMaterialPoints()
{
    if (! m_useMaterials) return;
    if (! m_materialPoints.empty()) return; // already allocated

    m_materialPointCount = (m_mosaicCount*m_brickCount)/(m_brickCount/m_textureSubdivCount)+1;
    std::vector<TerrainMaterialPoint>(m_materialPointCount*m_materialPointCount).swap(m_materialPoints);

    for (int i = 0; i < m_materialPointCount * m_materialPointCount; i++)
    {
        for (int j = 0; j < 4; j++)
            m_materialPoints[i].mat[j] = 0;
    }
}

void CTerrain::FlushMaterialPoints()
{
    m_materialPoints.clear();
}

bool CTerrain::CreateSquare(int x, int y)
{
    Material mat;
    mat.diffuse = Color(1.0f, 1.0f, 1.0f);
    mat.ambient = Color(0.0f, 0.0f, 0.0f);

    int objRank = m_engine->CreateObject();
    m_engine->SetObjectType(objRank, ENG_OBJTYPE_TERRAIN);

    m_objRanks[x+y*m_mosaicCount] = objRank;

    for (int step = 0; step < m_depth; step++)
    {
        CreateMosaic(x, y, 1 << step, objRank, mat);
    }

    return true;
}

bool CTerrain::CreateObjects()
{
    AdjustRelief();

    for (int y = 0; y < m_mosaicCount; y++)
    {
        for (int x = 0; x < m_mosaicCount; x++)
            CreateSquare(x, y);
    }

    AcCreateBlocks();
    AcCreateSkirt();
    AcCreateGroundMap();

    return true;
}

// Autocolobot perf (web, round 3): far terrain. A patch is one draw per texture it uses, and a view of 1300 m has
// ~600 such draws where one of 600 m has ~300: what a phone pays for is the calls. So the patches are also kept
// joined in blocks of 5 x 5 (the patches that share a shadow texture): the same triangles,
// one strip per texture for the whole block. The engine draws a block in place of its patches while all of it is
// farther from the eye than the look knob "farblock" (CEngine::Draw3DScene). Nothing changes in the picture.
// Costs the terrain's vertices a second time.
void CTerrain::AcCreateBlocks()
{
#ifdef __EMSCRIPTEN__
    const int n = 5;
    if (m_depth != 1 || m_mosaicCount % n != 0 || m_mosaicCount <= n) return;
    const int count = m_mosaicCount / n;
    m_engine->AcTerrainBlocksClear();
    std::vector<int>(count * count, -1).swap(m_acBlockRanks);
    for (int by = 0; by < count; by++)
    {
        for (int bx = 0; bx < count; bx++)
            AcCreateBlock(bx, by);
    }
#endif
}

Math::Vector CTerrain::AcRenderVector(int x, int y)
{
    Math::Vector p = GetVector(x, y);
#ifdef __EMSCRIPTEN__
    const int n = m_mosaicCount * m_brickCount;
    const int k = std::min(std::min(x, y), std::min(n - x, n - y));
    if (k < 0 || k > 2 || m_relief.empty() || n < 40 || LookGet("rim", 1.0f) < 0.5f) return p;
    // (the full game: only a map with the raised border has a crest to smooth, as AcCreateSkirt)
    if (GetVector(0, 0).y < 200.0f || GetVector(n, n).y < 200.0f) return p;
    // the crest: the mean of five heights along the edge (at a corner, along both), fully on the outermost row,
    // less on the two behind it
    float sum = 0.0f;
    int count = 0;
    const bool alongX = (k == y || k == n - y), alongY = (k == x || k == n - x);
    for (int d = -2; d <= 2; d++)
    {
        if (alongX) { sum += GetVector(std::min(std::max(x + d, 0), n), y).y; count++; }
        if (alongY) { sum += GetVector(x, std::min(std::max(y + d, 0), n)).y; count++; }
    }
    const float w = (3.0f - k) / 3.0f;
    p.y += (sum / count - p.y) * w;
#endif
    return p;
}

bool CTerrain::AcLookGround()
{
    const float fit = LookGet("fit", -1.0f);
    if (fit > 0.5f) return true;
    if (fit > -0.5f) return false;
    if (!m_useMaterials || m_materials.empty()) return false;
    if (AcArena()) return true;
    for (const TerrainMaterial& tm : m_materials)
    {
        if (tm.texName.find("roca2") == std::string::npos && tm.texName.find("rocb2") == std::string::npos) return false;
    }
    return true;
}

bool CTerrain::AcArena()
{
    const float arena = LookGet("arena", -1.0f);
    if (arena > 0.5f) return true;
    if (arena > -0.5f) return false;
    return m_acReliefName.find("relief_volcano_big") != std::string::npos;
}

Math::Vector CTerrain::AcArenaVent()
{
    Math::Vector p(0.0f, 0.0f, 0.0f);
    p.y = GetFloorLevel(p, true);
    return p;
}

void CTerrain::AcCreateGroundMap()
{
    m_acGroundMapInv = 0.0f;
    const int n = m_mosaicCount * m_brickCount;
    if (m_relief.empty() || n < 8 || LookGet("groundmap", 1.0f) < 0.5f) return;
    if (!AcLookGround()) return;   // (the full game: only look 2's own ground reads the map)
    const int SIZE = 512;
    std::vector<float> h((n + 1) * (n + 1));
    for (int y = 0; y <= n; y++)
        for (int x = 0; x <= n; x++)
            h[x + y * (n + 1)] = AcRenderVector(x, y).y;
    auto H = [&](int x, int y) { return h[std::min(std::max(x, 0), n) + std::min(std::max(y, 0), n) * (n + 1)]; };

    // grass per tile edge (TerrainMaterial up / right / down / left), at 4 x 4 points per tile, then blurred
    const int tile = m_brickCount / m_textureSubdivCount, tiles = tile > 0 ? n / tile : 0;
    const int G = tiles * 4;
    std::vector<float> grass;
    int grassId = -1;
    if (m_useMaterials && tiles > 0 && static_cast<int>(m_materialPoints.size()) >= m_materialPointCount * m_materialPointCount)
    {
        // (which material is the grass is not written in the map's data: look knob "grassid", default 2, the
        // duel's map)
        grassId = static_cast<int>(LookGet("grassid", 2.0f));
        std::vector<float> g(G * G), t(G * G);
        const float mx[4] = { 0.5f, 1.0f, 0.5f, 0.0f }, my[4] = { 1.0f, 0.5f, 0.0f, 0.5f };
        for (int y = 0; y < G; y++)
        {
            for (int x = 0; x < G; x++)
            {
                const TerrainMaterialPoint& mp = m_materialPoints[(x / 4) + (y / 4) * m_materialPointCount];
                const float u = (x % 4 + 0.5f) / 4.0f, v = (y % 4 + 0.5f) / 4.0f;
                float sum = 0.0f, wsum = 0.0f;
                for (int i = 0; i < 4; i++)
                {
                    const float d2 = (u - mx[i]) * (u - mx[i]) + (v - my[i]) * (v - my[i]);
                    const float w = 1.0f / (d2 + 0.03f);
                    wsum += w;
                    if (mp.mat[i] == grassId) sum += w;
                }
                g[x + y * G] = sum / wsum;
            }
        }
        const float k[5] = { 0.12f, 0.23f, 0.30f, 0.23f, 0.12f };
        for (int pass = 0; pass < 2; pass++)
        {
            for (int y = 0; y < G; y++)
                for (int x = 0; x < G; x++)
                {
                    float sum = 0.0f;
                    for (int d = -2; d <= 2; d++)
                    {
                        const int xx = std::min(std::max(pass == 0 ? x + d : x, 0), G - 1), yy = std::min(std::max(pass == 0 ? y : y + d, 0), G - 1);
                        sum += k[d + 2] * g[xx + yy * G];
                    }
                    t[x + y * G] = sum;
                }
            g.swap(t);
        }
        if (AcArena())
        {
            // The arena: grass by where a point lies, not by the tiles. From the ring's crest outwards it is green
            // land; on the cone's foot, just above the lagoon, moss and scrub in patches (a cover near a half, which
            // the shader's noise breaks into patches); none on the beaches.
            const float half = n * m_brickSize / 2.0f, sea = m_water != nullptr ? m_water->GetLevel() : 0.0f;
            auto ramp = [](float a, float b, float v) { const float t = std::min(std::max((v - a) / (b - a), 0.0f), 1.0f); return t * t * (3.0f - 2.0f * t); };
            for (int y = 0; y < G; y++)
            {
                for (int x = 0; x < G; x++)
                {
                    const float wx = ((x + 0.5f) / G * 2.0f - 1.0f) * half, wz = ((y + 0.5f) / G * 2.0f - 1.0f) * half;
                    const float r = std::sqrt(wx * wx + wz * wz);
                    const float hgt = H(static_cast<int>((x + 0.5f) / G * n + 0.5f), static_cast<int>((y + 0.5f) / G * n + 0.5f));
                    const float outer = ramp(3250.0f, 3650.0f, r);
                    const float moss = 0.38f * ramp(sea + 6.0f, sea + 16.0f, hgt) * (1.0f - ramp(sea + 30.0f, sea + 62.0f, hgt)) * (1.0f - ramp(1700.0f, 2100.0f, r));
                    g[x + y * G] = std::max(outer, moss) * ramp(sea + 2.0f, sea + 9.0f, hgt);
                }
            }
        }
        grass.swap(g);
    }

    std::vector<float> map(static_cast<size_t>(SIZE) * SIZE * 4);
    for (int ty = 0; ty < SIZE; ty++)
    {
        for (int tx = 0; tx < SIZE; tx++)
        {
            // the relief as a cubic B-spline through the grid's heights: its slope
            const float gx = (tx + 0.5f) / SIZE * n, gy = (ty + 0.5f) / SIZE * n;
            const int ix = static_cast<int>(std::floor(gx)), iy = static_cast<int>(std::floor(gy));
            const float fx = gx - ix, fy = gy - iy;
            auto W = [](float t, float* w, float* d)
            {
                const float u = 1.0f - t;
                w[0] = u * u * u / 6.0f;
                w[1] = (3.0f * t * t * t - 6.0f * t * t + 4.0f) / 6.0f;
                w[2] = (-3.0f * t * t * t + 3.0f * t * t + 3.0f * t + 1.0f) / 6.0f;
                w[3] = t * t * t / 6.0f;
                d[0] = -u * u / 2.0f;
                d[1] = (9.0f * t * t - 12.0f * t) / 6.0f;
                d[2] = (-9.0f * t * t + 6.0f * t + 3.0f) / 6.0f;
                d[3] = t * t / 2.0f;
            };
            float wx[4], dx[4], wy[4], dy[4];
            W(fx, wx, dx);
            W(fy, wy, dy);
            float hx = 0.0f, hy = 0.0f, hh = 0.0f;
            for (int j = 0; j < 4; j++)
                for (int i = 0; i < 4; i++)
                {
                    const float v = H(ix - 1 + i, iy - 1 + j);
                    hx += dx[i] * wy[j] * v;
                    hy += wx[i] * dy[j] * v;
                    hh += wx[i] * wy[j] * v;
                }
            Math::Vector nrm = Normalize(Math::Vector(-hx / m_brickSize, 1.0f, -hy / m_brickSize));
            float* o = &map[(tx + ty * SIZE) * 4];
            o[0] = nrm.x;
            o[1] = nrm.z;
            o[2] = 0.0f;
            o[3] = hh;
            if (!grass.empty())
            {
                // (bilinear in the 4 x 4-per-tile grid)
                const float qx = (tx + 0.5f) / SIZE * G - 0.5f, qy = (ty + 0.5f) / SIZE * G - 0.5f;
                const int jx = static_cast<int>(std::floor(qx)), jy = static_cast<int>(std::floor(qy));
                const float ax = qx - jx, ay = qy - jy;
                auto Gr = [&](int x, int y) { return grass[std::min(std::max(x, 0), G - 1) + std::min(std::max(y, 0), G - 1) * G]; };
                o[2] = (Gr(jx, jy) * (1.0f - ax) + Gr(jx + 1, jy) * ax) * (1.0f - ay) + (Gr(jx, jy + 1) * (1.0f - ax) + Gr(jx + 1, jy + 1) * ax) * ay;
            }
        }
    }
    if (m_engine->GetDevice()->LookGroundMap(map.data(), SIZE))
        m_acGroundMapInv = (grass.empty() ? -1.0f : 1.0f) / (n * m_brickSize);
}

float CTerrain::AcRimHalf()
{
    return m_acSkirtRanks.empty() ? 0.0f : m_mosaicCount * m_brickCount * m_brickSize / 2.0f;
}

void CTerrain::AcSkirtShow(bool show)
{
    if (show == m_acSkirtShown) return;
    m_acSkirtShown = show;
    for (int objRank : m_acSkirtRanks) m_engine->SetObjectDrawWorld(objRank, show);
}

void CTerrain::AcCreateSkirt()
{
#ifdef __EMSCRIPTEN__
    const int n = m_mosaicCount * m_brickCount;
    if (!m_acSkirtRanks.empty() || !m_useMaterials || m_relief.empty() || n < 40 || LookGet("rim", 1.0f) < 0.5f) return;
    if (m_water == nullptr || m_water->GetLevel() < 0.01f) return;
    // only where the map has the raised border (LoadRelief's adjustBorder): its corners stand high
    if (GetVector(0, 0).y < 200.0f || GetVector(n, n).y < 200.0f) return;
    const float sea = m_water->GetLevel() - 0.5f;

    // bare rock: the material whose four corners are the terrain's first (the "init") material
    const TerrainMaterial* rock = nullptr;
    for (const TerrainMaterial& tm : m_materials)
    {
        if (tm.mat[0] == tm.mat[1] && tm.mat[1] == tm.mat[2] && tm.mat[2] == tm.mat[3] && tm.id == m_materialPoints[0].id) rock = &tm;
    }
    if (rock == nullptr) rock = FindMaterial(m_materialPoints[0].id);
    if (rock == nullptr) return;

    // rings going outwards: distance from the map's edge, share of the crest's height above the sea, roughness
    static const int RINGS = 7;
    static const float DIST[RINGS]  = { 0.0f, 26.0f, 70.0f, 140.0f, 230.0f, 330.0f, 430.0f };
    static const float SHARE[RINGS] = { 1.0f, 1.015f, 0.92f, 0.70f, 0.42f, 0.17f, 0.0f };
    static const float ROUGH[RINGS] = { 0.0f, 6.0f, 22.0f, 34.0f, 30.0f, 16.0f, 0.0f };
    const int CORNER = 5;     // columns fanned round each corner
    auto noise = [](float x, float z)
    {
        // smooth, the same for the same place (the sides meet at the corners)
        auto hash = [](float a, float b) { float v = sinf(a * 127.1f + b * 311.7f) * 43758.5453f; return v - floorf(v); };
        float fx = floorf(x), fz = floorf(z), ux = x - fx, uz = z - fz;
        ux = ux * ux * (3.0f - 2.0f * ux); uz = uz * uz * (3.0f - 2.0f * uz);
        return (hash(fx, fz) * (1.0f - ux) + hash(fx + 1.0f, fz) * ux) * (1.0f - uz)
             + (hash(fx, fz + 1.0f) * (1.0f - ux) + hash(fx + 1.0f, fz + 1.0f) * ux) * uz;
    };

    const float dp = 1.0f / 512.0f, tile = 1.0f / m_textureSubdivCount;
    Material mat;
    mat.diffuse = Color(1.0f, 1.0f, 1.0f);
    mat.ambient = Color(0.0f, 0.0f, 0.0f);

    for (int side = 0; side < 4; side++)
    {
        // this side's outward direction and the one before it (the corner fans from that to this)
        static const float OUT[4][2] = { { 0.0f, -1.0f }, { 1.0f, 0.0f }, { 0.0f, 1.0f }, { -1.0f, 0.0f } };
        const float* out = OUT[side];
        const float* prev = OUT[(side + 3) % 4];
        const int cols = CORNER + n + 1;
        std::vector<Math::Vector> pos(cols * RINGS);
        for (int c = 0; c < cols; c++)
        {
            int i = std::max(0, c - CORNER);
            int gx = side == 0 ? i : side == 1 ? n : side == 2 ? n - i : 0;
            int gy = side == 0 ? 0 : side == 1 ? i : side == 2 ? n : n - i;
            float dx = out[0], dz = out[1];
            if (c < CORNER)
            {
                float a = (Math::PI / 2.0f) * c / CORNER;
                dx = prev[0] * cosf(a) + out[0] * sinf(a);
                dz = prev[1] * cosf(a) + out[1] * sinf(a);
            }
            Math::Vector base = AcRenderVector(gx, gy);
            for (int r = 0; r < RINGS; r++)
            {
                Math::Vector p(base.x + dx * DIST[r], 0.0f, base.z + dz * DIST[r]);
                float nz = noise(p.x * 0.021f, p.z * 0.021f) - 0.5f, nz2 = noise(p.x * 0.006f + 31.0f, p.z * 0.006f - 17.0f) - 0.5f;
                p.y = sea + (base.y - sea) * SHARE[r] + ROUGH[r] * (nz * 1.4f + nz2 * 1.8f);
                if (r > 0 && r < RINGS - 1)
                {
                    // spurs and gullies: the rings wander in and out
                    float push = DIST[r] * 0.16f * (nz2 * 2.0f);
                    p.x += dx * push; p.z += dz * push;
                }
                if (r == RINGS - 1) p.y = sea;
                pos[c * RINGS + r] = p;
            }
        }
        EngineBaseObjDataTier buffer;
        buffer.type = ENG_TRIANGLE_TYPE_SURFACE;
        buffer.material = mat;
        buffer.state = ENG_RSTATE_WRAP | ENG_RSTATE_SECOND | ENG_RSTATE_DUAL_BLACK;
        buffer.vertices.reserve((cols - 1) * (RINGS * 2 + 2));
        auto vertexAt = [&](int c, int r)
        {
            const Math::Vector& p = pos[c * RINGS + r];
            const Math::Vector& a = pos[std::max(c - 1, 0) * RINGS + r];
            const Math::Vector& b = pos[std::min(c + 1, cols - 1) * RINGS + r];
            const Math::Vector& d = pos[c * RINGS + std::max(r - 1, 0)];
            const Math::Vector& e = pos[c * RINGS + std::min(r + 1, RINGS - 1)];
            Math::Vector nrm = CrossProduct(b - a, e - d);
            if (nrm.Length() < 0.0001f) nrm = Math::Vector(0.0f, 1.0f, 0.0f);
            nrm = Normalize(nrm);
            if (nrm.y < 0.0f) nrm = nrm * -1.0f;
            VertexTex2 v;
            v.coord = p;
            v.normal = nrm;
            v.texCoord = Math::Point(rock->uv.x + ((c & 1) ? tile - dp : dp), rock->uv.y + ((r & 1) ? tile - dp : dp));
            v.texCoord2 = Math::Point(0.5f, 0.5f);
            return v;
        };
        for (int c = 0; c + 1 < cols; c++)
        {
            // one strip per column pair, joined by two repeated vertices (as the patches' rows are)
            if (!buffer.vertices.empty())
            {
                buffer.vertices.push_back(buffer.vertices.back());
                buffer.vertices.push_back(vertexAt(c, 0));
            }
            for (int r = 0; r < RINGS; r++)
            {
                buffer.vertices.push_back(vertexAt(c, r));
                buffer.vertices.push_back(vertexAt(c + 1, r));
            }
        }
        int objRank = m_engine->CreateObject();
        m_engine->SetObjectType(objRank, ENG_OBJTYPE_TERRAIN);
        int baseObjRank = m_engine->CreateBaseObject();
        m_engine->SetObjectBaseRank(objRank, baseObjRank);
        m_engine->AddBaseObjQuick(baseObjRank, buffer, rock->texName, "shadow00.png", true);
        Math::Matrix transform;
        transform.LoadIdentity();
        m_engine->SetObjectTransform(objRank, transform);
        m_engine->SetObjectDrawWorld(objRank, false);
        m_acSkirtRanks.push_back(objRank);
    }
    m_acSkirtShown = false;
#endif
}

void CTerrain::AcCreateBlock(int bx, int by)
{
#ifdef __EMSCRIPTEN__
    const int n = 5;
    const int count = m_mosaicCount / n;
    const float patch = m_brickCount * m_brickSize;
    const float half = m_mosaicCount * patch / 2.0f;

    AcBlockSink sink;
    sink.origin = Math::Vector((bx * n + n / 2.0f) * patch - half, 0.0f, (by * n + n / 2.0f) * patch - half);

    Material mat;
    mat.diffuse = Color(1.0f, 1.0f, 1.0f);
    mat.ambient = Color(0.0f, 0.0f, 0.0f);

    m_acSink = &sink;
    for (int y = by * n; y < (by + 1) * n; y++)
    {
        for (int x = bx * n; x < (bx + 1) * n; x++)
            CreateMosaic(x, y, 1, -1, mat);
    }
    m_acSink = nullptr;

    int& objRank = m_acBlockRanks[bx + by * count];
    int block = bx + by * count + 1;
    if (objRank != -1)
    {
        // built again (Terraform): the block keeps its number
        int old = m_engine->GetObjectBaseRank(objRank);
        if (old != -1) m_engine->DeleteBaseObject(old);
        m_engine->DeleteObject(objRank);
    }
    else
    {
        block = m_engine->AcTerrainBlockAdd(sink.origin, n * patch * 0.7072f);
    }

    objRank = m_engine->CreateObject();
    m_engine->SetObjectType(objRank, ENG_OBJTYPE_TERRAIN);
    m_engine->AcSetObjectBlock(objRank, -block);
    int baseObjRank = m_engine->CreateBaseObject();
    m_engine->SetObjectBaseRank(objRank, baseObjRank);
    for (auto& t : sink.perTexture)
        m_engine->AddBaseObjQuick(baseObjRank, t.second, t.first.first, t.first.second, true);

    Math::Matrix transform;
    transform.LoadIdentity();
    transform.Set(1, 4, sink.origin.x);
    transform.Set(3, 4, sink.origin.z);
    m_engine->SetObjectTransform(objRank, transform);

    for (int y = by * n; y < (by + 1) * n; y++)
    {
        for (int x = bx * n; x < (bx + 1) * n; x++)
        {
            int patchRank = m_objRanks[x + y * m_mosaicCount];
            if (patchRank != -1) m_engine->AcSetObjectBlock(patchRank, block);
        }
    }
#else
    (void) bx; (void) by;
#endif
}

/** ATTENTION: ok only with m_depth = 2! */
bool CTerrain::Terraform(const Math::Vector &p1, const Math::Vector &p2, float height)
{
    float dim = (m_mosaicCount*m_brickCount*m_brickSize)/2.0f;

    Math::IntPoint tp1, tp2;
    tp1.x = static_cast<int>((p1.x+dim+m_brickSize/2.0f)/m_brickSize);
    tp1.y = static_cast<int>((p1.z+dim+m_brickSize/2.0f)/m_brickSize);
    tp2.x = static_cast<int>((p2.x+dim+m_brickSize/2.0f)/m_brickSize);
    tp2.y = static_cast<int>((p2.z+dim+m_brickSize/2.0f)/m_brickSize);

    if (tp1.x > tp2.x)
    {
        int x = tp1.x;
        tp1.x = tp2.x;
        tp2.x = x;
    }

    if (tp1.y > tp2.y)
    {
        int y = tp1.y;
        tp1.y = tp2.y;
        tp2.y = y;
    }

    int size = (m_mosaicCount*m_brickCount)+1;

    // Calculates the current average height
    float avg = 0.0f;
    int nb = 0;
    for (int y = tp1.y; y <= tp2.y; y++)
    {
        for (int x = tp1.x; x <= tp2.x; x++)
        {
            avg += m_relief[x+y*size];
            nb ++;
        }
    }
    avg /= static_cast<float>(nb);

    // Changes the description of the relief
    for (int y = tp1.y; y <= tp2.y; y++)
    {
        for (int x = tp1.x; x <= tp2.x; x++)
        {
            m_relief[x+y*size] = avg+height;

            if (x % m_brickCount == 0 && y % m_depth != 0)
            {
                m_relief[(x+0)+(y-1)*size] = avg+height;
                m_relief[(x+0)+(y+1)*size] = avg+height;
            }

            if (y % m_brickCount == 0 && x % m_depth != 0)
            {
                m_relief[(x-1)+(y+0)*size] = avg+height;
                m_relief[(x+1)+(y+0)*size] = avg+height;
            }
        }
    }
    AdjustRelief();

    Math::IntPoint pp1, pp2;
    pp1.x = (tp1.x-2)/m_brickCount;
    pp1.y = (tp1.y-2)/m_brickCount;
    pp2.x = (tp2.x+1)/m_brickCount;
    pp2.y = (tp2.y+1)/m_brickCount;

    if (pp1.x <  0            ) pp1.x = 0;
    if (pp1.x >= m_mosaicCount) pp1.x = m_mosaicCount-1;
    if (pp1.y <  0            ) pp1.y = 0;
    if (pp1.y >= m_mosaicCount) pp1.y = m_mosaicCount-1;

    for (int y = pp1.y; y <= pp2.y; y++)
    {
        for (int x = pp1.x; x <= pp2.x; x++)
        {
            int objRank = m_objRanks[x+y*m_mosaicCount];
            int baseObjRank = m_engine->GetObjectBaseRank(objRank);
            m_engine->DeleteBaseObject(baseObjRank);
            m_engine->DeleteObject(objRank);
            CreateSquare(x, y);  // recreates the square
        }
    }
    if (!m_acBlockRanks.empty())     // Autocolobot: and the far blocks these squares are part of
    {
        for (int by = pp1.y / 5; by <= pp2.y / 5; by++)
        {
            for (int bx = pp1.x / 5; bx <= pp2.x / 5; bx++)
            {
                if (bx < m_mosaicCount / 5 && by < m_mosaicCount / 5) AcCreateBlock(bx, by);
            }
        }
    }
    m_engine->Update();

    return true;
}

void CTerrain::SetWind(Math::Vector speed)
{
    m_wind = speed;
}

Math::Vector CTerrain::GetWind()
{
    return m_wind;
}

float CTerrain::GetFineSlope(const Math::Vector &pos)
{
    Math::Vector n;
    if (! GetNormal(n, pos)) return 0.0f;
    return fabs(Math::RotateAngle(Math::Point(n.x, n.z).Length(), n.y) - Math::PI/2.0f);
}

float CTerrain::GetCoarseSlope(const Math::Vector &pos)
{
    if (m_relief.empty()) return 0.0f;

    float dim = (m_mosaicCount*m_brickCount*m_brickSize)/2.0f;

    int x = static_cast<int>((pos.x+dim)/m_brickSize);
    int y = static_cast<int>((pos.z+dim)/m_brickSize);

    if ( x < 0 || x >= m_mosaicCount*m_brickCount ||
         y < 0 || y >= m_mosaicCount*m_brickCount ) return 0.0f;

    float level[4] =
    {
        m_relief[(x+0)+(y+0)*(m_mosaicCount*m_brickCount+1)],
        m_relief[(x+1)+(y+0)*(m_mosaicCount*m_brickCount+1)],
        m_relief[(x+0)+(y+1)*(m_mosaicCount*m_brickCount+1)],
        m_relief[(x+1)+(y+1)*(m_mosaicCount*m_brickCount+1)],
    };

    float min = Math::Min(level[0], level[1], level[2], level[3]);
    float max = Math::Max(level[0], level[1], level[2], level[3]);

    return atanf((max-min)/m_brickSize);
}

bool CTerrain::GetNormal(Math::Vector &n, const Math::Vector &p)
{
    float dim = (m_mosaicCount*m_brickCount*m_brickSize)/2.0f;

    int x = static_cast<int>((p.x+dim)/m_brickSize);
    int y = static_cast<int>((p.z+dim)/m_brickSize);

    if ( x < 0 || x > m_mosaicCount*m_brickCount ||
         y < 0 || y > m_mosaicCount*m_brickCount )  return false;

    Math::Vector p1 = GetVector(x+0, y+0);
    Math::Vector p2 = GetVector(x+1, y+0);
    Math::Vector p3 = GetVector(x+0, y+1);
    Math::Vector p4 = GetVector(x+1, y+1);

    if ( fabs(p.z - p2.z) < fabs(p.x - p2.x) )
        n = Math::NormalToPlane(p1,p2,p3);
    else
        n = Math::NormalToPlane(p2,p4,p3);

    return true;
}

float CTerrain::GetFloorLevel(const Math::Vector &pos, bool brut, bool water)
{
    float dim = (m_mosaicCount*m_brickCount*m_brickSize)/2.0f;

    int x = static_cast<int>((pos.x+dim)/m_brickSize);
    int y = static_cast<int>((pos.z+dim)/m_brickSize);

    if ( x < 0 || x > m_mosaicCount*m_brickCount ||
         y < 0 || y > m_mosaicCount*m_brickCount )  return false;

    Math::Vector p1 = GetVector(x+0, y+0);
    Math::Vector p2 = GetVector(x+1, y+0);
    Math::Vector p3 = GetVector(x+0, y+1);
    Math::Vector p4 = GetVector(x+1, y+1);

    Math::Vector ps = pos;
    if ( fabs(pos.z-p2.z) < fabs(pos.x-p2.x) )
    {
        if ( !IntersectY(p1, p2, p3, ps) )  return 0.0f;
    }
    else
    {
        if ( !IntersectY(p2, p4, p3, ps) )  return 0.0f;
    }

    if (! brut) AdjustBuildingLevel(ps);

    if (water)  // not going underwater?
    {
        float level = m_water->GetLevel();
        if (ps.y < level) ps.y = level;  // not under water
    }

    return ps.y;
}

float CTerrain::GetHeightToFloor(const Math::Vector &pos, bool brut, bool water)
{
    float dim = (m_mosaicCount*m_brickCount*m_brickSize)/2.0f;

    int x = static_cast<int>((pos.x+dim)/m_brickSize);
    int y = static_cast<int>((pos.z+dim)/m_brickSize);

    if ( x < 0 || x > m_mosaicCount*m_brickCount ||
         y < 0 || y > m_mosaicCount*m_brickCount )  return false;

    Math::Vector p1 = GetVector(x+0, y+0);
    Math::Vector p2 = GetVector(x+1, y+0);
    Math::Vector p3 = GetVector(x+0, y+1);
    Math::Vector p4 = GetVector(x+1, y+1);

    Math::Vector ps = pos;
    if ( fabs(pos.z-p2.z) < fabs(pos.x-p2.x) )
    {
        if ( !IntersectY(p1, p2, p3, ps) )  return 0.0f;
    }
    else
    {
        if ( !IntersectY(p2, p4, p3, ps) )  return 0.0f;
    }

    if (! brut) AdjustBuildingLevel(ps);

    if (water)  // not going underwater?
    {
        float level = m_water->GetLevel();
        if (ps.y < level ) ps.y = level;  // not under water
    }

    return pos.y-ps.y;
}

bool CTerrain::AdjustToFloor(Math::Vector &pos, bool brut, bool water)
{
    float dim = (m_mosaicCount*m_brickCount*m_brickSize)/2.0f;

    int x = static_cast<int>((pos.x + dim) / m_brickSize);
    int y = static_cast<int>((pos.z + dim) / m_brickSize);

    if ( x < 0 || x > m_mosaicCount*m_brickCount ||
         y < 0 || y > m_mosaicCount*m_brickCount )  return false;

    Math::Vector p1 = GetVector(x+0, y+0);
    Math::Vector p2 = GetVector(x+1, y+0);
    Math::Vector p3 = GetVector(x+0, y+1);
    Math::Vector p4 = GetVector(x+1, y+1);

    if (fabs(pos.z - p2.z) < fabs(pos.x - p2.x))
    {
        if (! Math::IntersectY(p1, p2, p3, pos)) return false;
    }
    else
    {
        if (! Math::IntersectY(p2, p4, p3, pos)) return false;
    }

    if (! brut) AdjustBuildingLevel(pos);

    if (water)  // not going underwater?
    {
        float level = m_water->GetLevel();
        if (pos.y < level) pos.y = level;  // not under water
    }

    return true;
}

/**
 * \param pos position to adjust
 * \returns \c false if the initial coordinate was outside terrain area; \c true otherwise
 */
bool CTerrain::AdjustToStandardBounds(Math::Vector& pos)
{
    bool ok = true;

    // In _TEEN there used to be a limit of 0.98f
    float limit = (m_mosaicCount*m_brickCount*m_brickSize)/2.0f*0.92f;

    if (pos.x < -limit)
    {
        pos.x = -limit;
        ok = false;
    }

    if (pos.z < -limit)
    {
        pos.z = -limit;
        ok = false;
    }

    if (pos.x > limit)
    {
        pos.x = limit;
        ok = false;
    }

    if (pos.z > limit)
    {
        pos.z = limit;
        ok = false;
    }

    return ok;
}

/**
 * \param pos position to adjust
 * \param margin margin to the terrain border
 * \returns \c false if the initial coordinate was outside terrain area; \c true otherwise
 */
bool CTerrain::AdjustToBounds(Math::Vector& pos, float margin)
{
    bool ok = true;
    float limit = m_mosaicCount*m_brickCount*m_brickSize/2.0f - margin;

    if (pos.x < -limit)
    {
        pos.x = -limit;
        ok = false;
    }

    if (pos.z < -limit)
    {
        pos.z = -limit;
        ok = false;
    }

    if (pos.x > limit)
    {
        pos.x = limit;
        ok = false;
    }

    if (pos.z > limit)
    {
        pos.z = limit;
        ok = false;
    }

    return ok;
}

void CTerrain::FlushBuildingLevel()
{
    m_buildingLevels.clear();
}

bool CTerrain::AddBuildingLevel(Math::Vector center, float min, float max,
                                     float height, float factor)
{
    int i = 0;
    for ( ; i < static_cast<int>( m_buildingLevels.size() ); i++)
    {
        if ( center.x == m_buildingLevels[i].center.x &&
             center.z == m_buildingLevels[i].center.z )
        {
            break;
        }
    }

    if (i == static_cast<int>( m_buildingLevels.size() ))
        m_buildingLevels.push_back(BuildingLevel());

    m_buildingLevels[i].center   = center;
    m_buildingLevels[i].min      = min;
    m_buildingLevels[i].max      = max;
    m_buildingLevels[i].level    = GetFloorLevel(center, true);
    m_buildingLevels[i].height   = height;
    m_buildingLevels[i].factor   = factor;
    m_buildingLevels[i].bboxMinX = center.x-max;
    m_buildingLevels[i].bboxMaxX = center.x+max;
    m_buildingLevels[i].bboxMinZ = center.z-max;
    m_buildingLevels[i].bboxMaxZ = center.z+max;

    return true;
}

bool CTerrain::UpdateBuildingLevel(Math::Vector center)
{
    for (int i = 0; i < static_cast<int>( m_buildingLevels.size() ); i++)
    {
        if ( center.x == m_buildingLevels[i].center.x &&
             center.z == m_buildingLevels[i].center.z )
        {
            m_buildingLevels[i].center = center;
            m_buildingLevels[i].level  = GetFloorLevel(center, true);
            return true;
        }
    }
    return false;
}

bool CTerrain::DeleteBuildingLevel(Math::Vector center)
{
    for (int i = 0; i < static_cast<int>( m_buildingLevels.size() ); i++)
    {
        if ( center.x == m_buildingLevels[i].center.x &&
             center.z == m_buildingLevels[i].center.z )
        {
            for (int j = i+1; j < static_cast<int>( m_buildingLevels.size() ); j++)
                m_buildingLevels[j-1] = m_buildingLevels[j];

            m_buildingLevels.pop_back();
            return true;
        }
    }
    return false;
}

float CTerrain::GetBuildingFactor(const Math::Vector &pos)
{
    for (int i = 0; i < static_cast<int>( m_buildingLevels.size() ); i++)
    {
        if ( pos.x < m_buildingLevels[i].bboxMinX ||
             pos.x > m_buildingLevels[i].bboxMaxX ||
             pos.z < m_buildingLevels[i].bboxMinZ ||
             pos.z > m_buildingLevels[i].bboxMaxZ )  continue;

        float dist = Math::DistanceProjected(pos, m_buildingLevels[i].center);

        if (dist <= m_buildingLevels[i].max)
            return m_buildingLevels[i].factor;
    }
    return 1.0f;  // it is normal on the ground
}

void CTerrain::AdjustBuildingLevel(Math::Vector &p)
{
    for (int i = 0; i < static_cast<int>( m_buildingLevels.size() ); i++)
    {
        if ( p.x < m_buildingLevels[i].bboxMinX ||
             p.x > m_buildingLevels[i].bboxMaxX ||
             p.z < m_buildingLevels[i].bboxMinZ ||
             p.z > m_buildingLevels[i].bboxMaxZ ) continue;

        float dist = Math::DistanceProjected(p, m_buildingLevels[i].center);

        if (dist > m_buildingLevels[i].max) continue;

        if (dist < m_buildingLevels[i].min)
        {
            p.y = m_buildingLevels[i].level + m_buildingLevels[i].height;
            return;
        }

        Math::Vector border;
        border.x = ((p.x - m_buildingLevels[i].center.x) * m_buildingLevels[i].max) /
                   dist + m_buildingLevels[i].center.x;
        border.z = ((p.z - m_buildingLevels[i].center.z) * m_buildingLevels[i].max) /
                   dist + m_buildingLevels[i].center.z;

        float base = GetFloorLevel(border, true);

        p.y = (m_buildingLevels[i].max - dist) /
              (m_buildingLevels[i].max - m_buildingLevels[i].min) *
              (m_buildingLevels[i].level + m_buildingLevels[i].height-base) +
              base;

        return;
    }
}

float CTerrain::GetHardness(const Math::Vector &pos)
{
    float factor = GetBuildingFactor(pos);
    if (factor != 1.0f) return 1.0f;  // on building level

    if (m_materialPoints.empty()) return m_defaultHardness;

    float dim = (m_mosaicCount*m_brickCount*m_brickSize)/2.0f;

    int x, y;

    x = static_cast<int>((pos.x+dim)/m_brickSize);
    y = static_cast<int>((pos.z+dim)/m_brickSize);

    if ( x < 0 || x > m_mosaicCount*m_brickCount ||
         y < 0 || y > m_mosaicCount*m_brickCount )  return m_defaultHardness;

    x /= m_brickCount/m_textureSubdivCount;
    y /= m_brickCount/m_textureSubdivCount;

    if ( x < 0 || x >= m_materialPointCount ||
         y < 0 || y >= m_materialPointCount )  return m_defaultHardness;

    int id = m_materialPoints[x+y*m_materialPointCount].id;
    TerrainMaterial* tm = FindMaterial(id);
    if (tm == nullptr) return m_defaultHardness;

    return tm->hardness;
}

void CTerrain::ShowFlatGround(Math::Vector pos)
{
    static char table[41*41] = { 1 };

    float radius = 3200.0f/1024.0f;

    for (int y = 0; y <= 40; y++)
    {
        for (int x = 0; x <= 40; x++)
        {
            int i = x + y*41;
            table[i] = 0;

            Math::Vector p;
            p.x = (x-20)*radius;
            p.z = (y-20)*radius;
            p.y = 0.0f;

            if (Math::Point(p.x, p.y).Length() > 20.0f*radius)
                continue;

            float angle = GetFineSlope(pos+p);

            if (angle < TERRAIN_FLATLIMIT)
                table[i] = 1;
            else
                table[i] = 2;
        }
    }

    m_engine->CreateGroundMark(pos, 40.0f, 0.001f, 15.0f, 0.001f, 41, 41, table);
}

float CTerrain::GetFlatZoneRadius(Math::Vector center, float max)
{
    float angle = GetFineSlope(center);
    if (angle >= TERRAIN_FLATLIMIT)
        return 0.0f;

    float ref = GetFloorLevel(center, true);
    Math::Point c(center.x, center.z);
    float radius = 1.0f;

    while (radius <= max)
    {
        angle = 0.0f;
        int nb = static_cast<int>(2.0f*Math::PI*radius);
        if (nb < 8) nb = 8;

        Math::Point p (center.x+radius, center.z);
        for (int i = 0; i < nb; i++)
        {
            Math::Point result = Math::RotatePoint(c, angle, p);
            Math::Vector pos;
            pos.x = result.x;
            pos.z = result.y;
            float h = GetFloorLevel(pos, true);
            if ( fabs(h-ref) > 1.0f )  return radius;

            angle += Math::PI*2.0f/8.0f;
        }
        radius += 1.0f;
    }
    return max;
}

void CTerrain::SetFlyingMaxHeight(float height)
{
    m_flyingMaxHeight = height;
}

float CTerrain::GetFlyingMaxHeight()
{
    return m_flyingMaxHeight;
}

void CTerrain::FlushFlyingLimit()
{
    m_flyingMaxHeight = 280.0f;
    m_flyingLimits.clear();
}

void CTerrain::AddFlyingLimit(Math::Vector center,
                                   float extRadius, float intRadius,
                                   float maxHeight)
{
    FlyingLimit fl;
    fl.center    = center;
    fl.extRadius = extRadius;
    fl.intRadius = intRadius;
    fl.maxHeight = maxHeight;
    m_flyingLimits.push_back(fl);
}

float CTerrain::GetFlyingLimit(Math::Vector pos, bool noLimit)
{
    if (noLimit)
        return 280.0f;

    if (m_flyingLimits.empty())
        return m_flyingMaxHeight;

    for (int i = 0; i < static_cast<int>( m_flyingLimits.size() ); i++)
    {
        float dist = Math::DistanceProjected(pos, m_flyingLimits[i].center);

        if (dist >= m_flyingLimits[i].extRadius)
            continue;

        if (dist <= m_flyingLimits[i].intRadius)
            return m_flyingLimits[i].maxHeight;

        dist -= m_flyingLimits[i].intRadius;

        float h = dist * (m_flyingMaxHeight - m_flyingLimits[i].maxHeight) /
                  (m_flyingLimits[i].extRadius - m_flyingLimits[i].intRadius);

        return h + m_flyingLimits[i].maxHeight;
    }

    return m_flyingMaxHeight;
}


} // namespace Gfx
