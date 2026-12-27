// SPDX-License-Identifier: GPL-2.0-or-later
// RGANO 02.3 layer renderer, ported to current upstream (render-graph era).
// Display-only. Included from display3d.cpp after game headers; this is the
// single state-owning translation unit. Cap drawing is recorded from
// recordScenePass via display3d_recordRganoCaps (see rgano_cap.h).
// All inputs below come from iIMDShape, never the gameplay iIMDBaseShape.
#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

namespace wz_layers
{
using V=glm::vec3;
using T=glm::vec2;
constexpr int N=16;
constexpr int maxModels=8;
constexpr int maxJobs=12;
inline bool flag(const char *name)
{
    const char *s=std::getenv(name);
    return s && std::strcmp(s,"1")==0;
}
inline bool enabled(){static const bool e=flag("WZ_RGANO_LAYERS_023");return e;}
inline bool trace(){static const bool t=flag("WZ_RGANO_TRACE_02");return t;}
using Time=std::chrono::steady_clock;
inline double micros(Time::time_point begin)
{
    return std::chrono::duration<double,std::micro>(Time::now()-begin).count();
}

// Each octant bit has the same axis order as geometry.js exactModel.
// Each byte is MSB first. The packaged comparison decodes these actual cells.
inline unsigned morton(unsigned x,unsigned y,unsigned z)
{
    unsigned index=0;
    for (unsigned k=0;k<4;++k)
        index|=(((x>>k)&1u)|(((y>>k)&1u)<<1)|(((z>>k)&1u)<<2))<<(3*k);
    return index;
}
struct Vertex {V p;T uv;};
struct Edge
{
    T a,b; // X,Z
    float x(float z) const {return a.x+(b.x-a.x)*((z-a.y)/(b.y-a.y));}
};
struct Stroke
{
    V l0,r0,l1,r1;
    int row;
    bool reverse;
    float begin,end;
    V at(float t,float side) const
    {
        float u=reverse?1.f-t:t;
        return glm::mix(glm::mix(l0,r0,u),glm::mix(l1,r1,u),side);
    }
};
struct Band
{
    float low=0, high=0, total=0, start=0, finish=0;
    std::vector<Stroke> path;
    std::unique_ptr<iIMDShape> skin;
};
struct Model
{
    const iIMDShape *source=nullptr;
    std::vector<Band> bands;
    std::array<unsigned char,N*N*N/8> bits{};
    V lo{},hi{};
    std::string name;
    bool valid=false;
};
struct Job
{
    uint32_t id;
    const Model *model;
    int band;
    size_t stroke;
    float amount;
    glm::mat4 transform;
    V point(float side) const
    {
        const V v=model->bands[band].path[stroke].at(amount,side);
        return V(transform*glm::vec4(v,1.f));
    }
};
static std::vector<std::unique_ptr<Model>> models;
static std::vector<Job> jobs;
static void resetFrame(){jobs.clear();}
static void clearJobs(){jobs.clear();}
// Frees cached skins (GPU buffers): only call where GPU resource retirement
// is safe (init3DView / shutdown3DView_FullReset), not shutdown3DView.
static void shutdown(){jobs.clear();models.clear();}

// Exact UV interpolation on each original triangle cut by a material layer.
// The previous layers are ordinary Warzone textured triangles. There is no
// full-height unbuilt model behind them and no edit to the source model.
static std::unique_ptr<iIMDShape> skin(const iIMDShape &src,float y)
{
    auto s=std::make_unique<iIMDShape>();
    s->modelName=src.modelName;
    s->tilesetTextureFiles=src.tilesetTextureFiles;
    s->flags=src.flags;
    s->sradius=src.sradius;s->radius=src.radius;
    s->min=src.min;s->max=src.max;s->max.y=int(std::ceil(y));
    s->ocen=src.ocen;s->numFrames=src.numFrames;s->animInterval=src.animInterval;
    s->crossSection=src.crossSection;s->interpolate=src.interpolate;
    std::vector<float> positions,normals,uv;
    std::vector<uint16_t> indices;
    for(const auto &face:src.polys)
    {
        Vertex output[6];
        size_t n=0;
        for(int k=0;k<3;++k)
        {
            const int next=(k+1)%3;
            Vertex a{src.points[face.pindex[k]],face.texCoord[k]};
            Vertex b{src.points[face.pindex[next]],face.texCoord[next]};
            if(a.p.y<=y)output[n++]=a;
            if((a.p.y<=y)!=(b.p.y<=y))
            {
                float t=(y-a.p.y)/(b.p.y-a.p.y);
                output[n++]={glm::mix(a.p,b.p,t),glm::mix(a.uv,b.uv,t)};
            }
        }
        for(size_t j=2;j<n;++j)
        {
            V cross=glm::cross(output[j-1].p-output[0].p,output[j].p-output[0].p);
            if(glm::dot(cross,cross)<0.0000001f)continue;
            iIMDPoly triangle;
            triangle.flags=face.flags;triangle.normal=face.normal;triangle.texAnim=face.texAnim;
            unsigned corner=0;
            for(size_t q:{size_t(0),j-1,j})
            {
                const auto &v=output[q];
                triangle.pindex[corner]=uint32_t(indices.size());
                triangle.texCoord[corner]=v.uv;
                ++corner;
                indices.push_back(uint16_t(indices.size()));
                s->points.emplace_back(v.p);
                positions.insert(positions.end(),{v.p.x,v.p.y,v.p.z});
                uv.insert(uv.end(),{v.uv.x,v.uv.y,face.texAnim.x,face.texAnim.y});
                normals.insert(normals.end(),{face.normal.x,face.normal.y,face.normal.z});
            }
            s->polys.emplace_back(std::move(triangle));
        }
    }
    if(indices.empty()||indices.size()>=65535)return {};
    s->vertexCount=uint16_t(indices.size());
    s->pShadowPoints=&s->points;s->pShadowPolys=&s->polys;
    auto send=[&](int idx,const void *data,size_t size){
        using Buffer=gfx_api::buffer;
        auto type=idx==VBO_INDEX?Buffer::usage::index_buffer:Buffer::usage::vertex_buffer;
        auto *buf=gfx_api::context::get().create_buffer_object(type,gfx_api::context::buffer_storage_hint::static_draw,"RGANO layer");
        if(!buf)return false;
        s->buffers[idx]=buf;
        buf->upload(size,data);
        return true;
    };
    if(!send(VBO_VERTEX,positions.data(),positions.size()*sizeof(float))
       ||!send(VBO_NORMAL,normals.data(),normals.size()*sizeof(float))
       ||!send(VBO_TEXCOORD,uv.data(),uv.size()*sizeof(float))
       ||!send(VBO_INDEX,indices.data(),indices.size()*sizeof(uint16_t)))return {};
    return s;
}
static bool section(Model &m,int y,Band &b)
{
    // Piecewise linear sections. Split rows at edge endpoints to keep tips
    // on actual surfaces, including slanted walls and disconnected islands.
    std::vector<Edge> lines;
    std::vector<float> cuts;
    const float eps=std::min(0.02f,(b.high-b.low)*.01f);
    const float h=b.high-eps;
    for(const auto &face:m.source->polys)
    {
        T hit[3];size_t count=0;
        for(int k=0;k<3;++k)
        {
            V a=m.source->points[face.pindex[k]],c=m.source->points[face.pindex[(k+1)%3]];
            if((a.y<h)==(c.y<h))continue;
            auto p=glm::mix(a,c,(h-a.y)/(c.y-a.y));
            hit[count++]=T(p.x,p.z);
        }
        if(count==2&&std::abs(hit[0].y-hit[1].y)>.00001f)
        {
            lines.push_back({hit[0],hit[1]});
            cuts.push_back(hit[0].y);cuts.push_back(hit[1].y);
        }
    }
    const float dz=(m.hi.z-m.lo.z)/N;
    for(int z=0;z<=N;++z)cuts.push_back(m.lo.z+dz*z);
    std::sort(cuts.begin(),cuts.end());
    cuts.erase(std::unique(cuts.begin(),cuts.end(),[](float u,float v){return v-u<.002f;}),cuts.end());
    if(cuts.size()>1024)return false;
    auto hitsAt=[&](float z){
        std::vector<const Edge*> edges;
        for(const auto &e:lines)if((e.a.y<=z)!=(e.b.y<=z))edges.push_back(&e);
        std::sort(edges.begin(),edges.end(),[z](const Edge *l,const Edge *r){return l->x(z)<r->x(z);});
        return edges;
    };
    for(int z=0;z<N;++z)
    {
        const float cz=m.lo.z+(z+.5f)*dz;
        auto hits=hitsAt(cz);
        for(size_t j=1;j<hits.size();j+=2)for(int x=0;x<N;++x)
        {
            const float cx=m.lo.x+(x+.5f)*(m.hi.x-m.lo.x)/N;
            if(cx<hits[j-1]->x(cz)||cx>hits[j]->x(cz))continue;
            const unsigned k=morton(x,y,z);
            m.bits[k/8]|=static_cast<unsigned char>(128u>>(k%8));
        }
    }
    bool rev=(y%2)!=0;
    float weight=0;
    for(size_t k=1;k<cuts.size();++k)
    {
        const float z0=cuts[k-1],z1=cuts[k],mid=(z0+z1)*.5f;
        auto hits=hitsAt(mid);
        if(hits.empty())continue;
        if(hits.size()%2)return false; // an open contour cannot be filled safely
        int row=std::max(0,std::min(N-1,int((mid-m.lo.z)/dz)));
        for(size_t j=0;j<hits.size();j+=2)
        {
            const auto &a=*hits[rev?hits.size()-2-j:j],&c=*hits[rev?hits.size()-1-j:j+1];
            float span=c.x(mid)-a.x(mid);
            if(span<.001f)continue;
            float length=span*(z1-z0);
            b.path.push_back({{a.x(z0),h,z0},{c.x(z0),h,z0},{a.x(z1),h,z1},{c.x(z1),h,z1},
                              row,rev,weight,weight+length});
            weight+=length;
            if(b.path.size()>512)return false;
        }
        rev=!rev;
    }
    b.total=weight;
    return !b.path.empty()&&weight>0.f;
}
static bool build(Model &m,const iIMDShape &src)
{
    if(src.modelLevel||src.next||src.polys.empty()||src.polys.size()>1024||src.points.empty()
       ||!src.objanimdata.empty()||src.buffers[VBO_TANGENT]||src.numFrames>1)return false;
    m.lo=m.hi=src.points.front();
    for(const V &p:src.points)
    {
        for(int k=0;k<3;++k)
            if(!std::isfinite(p[k])||std::abs(p[k])>2048.f)return false;
        m.lo=glm::min(m.lo,p);m.hi=glm::max(m.hi,p);
    }
    for(const auto &f:src.polys)
    {
        for(const auto &uv:f.texCoord)if(!std::isfinite(uv.x)||!std::isfinite(uv.y))return false;
        for(unsigned j:f.pindex)if(j>=src.points.size())return false;
    }
    V range=m.hi-m.lo;
    if(range.x<1||range.y<8||range.z<1)return false;
    float weights=0;
    std::array<float,N+1> heights{};
    for(int y=0;y<=N;++y)heights[y]=m.lo.y+range.y*float(y)/N;
    // Keep roof plates at their authored heights.
    for(const auto &f:src.polys)
    {
        const float h=src.points[f.pindex[0]].y;
        if(h!=src.points[f.pindex[1]].y||h!=src.points[f.pindex[2]].y)continue;
        int at=int(std::round((h-m.lo.y)*N/range.y));
        if(at>0&&at<N&&std::abs(h-heights[at])<.4f*range.y/N)heights[at]=h;
    }
    for(int y=0;y<N;++y)
    {
        Band band;band.low=heights[y];band.high=heights[y+1];
        if(!section(m,y,band))return false;
        band.start=weights;
        // A perimeter-like weighting avoids spending every frame on the base.
        weights+=std::max(7.f,std::sqrt(band.total));
        band.finish=weights;
        m.bands.emplace_back(std::move(band));
    }
    for(int y=0;y<N;++y)
    {
        auto &band=m.bands[y];
        band.start/=weights;band.finish/=weights;
        if(y>0)
        {
            band.skin=skin(src,band.low);
            if(!band.skin)return false;
        }
    }
    return true;
}
static const Model *cached(const iIMDShape *src)
{
    for(const auto &m:models)if(m->source==src)return m->valid?m.get():nullptr;
    if(models.size()>=maxModels)return nullptr;
    const auto began=Time::now();
    auto m=std::make_unique<Model>();m->source=src;m->name=src->modelName.toStdString();
    m->valid=build(*m,*src);
    double cold=micros(began);
    if(trace())
    {
        std::fprintf(stderr,"RGCACHE %s %zu %zu %d %zu %.2f ",m->name.c_str(),src->points.size(),
                     src->polys.size(),int(m->valid),m->bands.size(),cold);
        for(auto c:m->bits)std::fprintf(stderr,"%02x",unsigned(c));
        std::fprintf(stderr,"\n");
    }
    if(!m->valid)m->bands.clear();
    models.emplace_back(std::move(m));
    return models.back()->valid?models.back().get():nullptr;
}

static bool draw(STRUCTURE *s,const iIMDShape *shape,int colour,PIELIGHT light,
                 const glm::mat4 &matrix,const glm::mat4 &view)
{
    if(!enabled() || game.type!=LEVEL_TYPE::SKIRMISH || NetPlay.bComms || NETisReplay()
       || selectedPlayer>=MAX_PLAYERS || NetPlay.players[selectedPlayer].isSpectator
       || s->player!=selectedPlayer || s->visibleForLocalDisplay()!=UBYTE_MAX
       || !s->pStructureType || s->status!=SS_BEING_BUILT || s->prebuiltImd
       || !s->sDisplay.imd || s->currentBuildPts<=0 || jobs.size()>=maxJobs)return false;
    // A bounded civilian scope. The geometry path below is independent of type.
    if(s->pStructureType->type!=REF_POWER_GEN&&s->pStructureType->type!=REF_RESEARCH)return false;
    const float progress=structureCompletionProgress(*s);
    if(!(progress>0.f&&progress<1.f))return false;
    const auto *model=cached(shape);
    if(!model)return false;
    int layer=0;
    while(layer+1<N&&progress>=model->bands[layer].finish)++layer;
    const auto &band=model->bands[layer];
    const float fraction=(progress-band.start)/(band.finish-band.start);
    const float laid=std::max(0.f,std::min(1.f,fraction))*band.total;
    size_t stroke=0;
    while(stroke+1<band.path.size()&&laid>=band.path[stroke].end)++stroke;
    const auto &seg=band.path[stroke];
    const float amount=std::max(0.f,std::min(1.f,(laid-seg.begin)/(seg.end-seg.begin)));
    if(band.skin)pie_Draw3DShape(band.skin.get(),0,colour,light,pie_SHADOW,0,matrix,view);
    jobs.push_back({s->id,model,layer,stroke,amount,matrix});
    if(trace())
    {
        V q=jobs.back().point(.5f);
        std::fprintf(stderr,"RGLAYER %u %u %u %s %.6f %d %zu %zu %.6f %.5f %.5f %.5f %.5f %.5f %zu\n",
             unsigned(gameTime),unsigned(graphicsTime),s->id,model->name.c_str(),double(progress),layer,stroke,band.path.size(),
             double(amount),double(band.low),double(band.high),double(q.x),double(q.y),double(q.z),
             band.skin?band.skin->polys.size():size_t(0));
    }
    return true;
}
static bool contact(const DROID *worker,const STRUCTURE *s,Vector3f &a,Vector3f &b,Vector3i &effect)
{
    if(!enabled()||worker->action!=DACTION_BUILD||worker->player!=selectedPlayer)return false;
    for(const auto &job:jobs)if(job.id==s->id)
    {
        const V p=job.point(.5f), lo=job.point(.16f),hi=job.point(.84f);
        a=lo;b=hi;
        effect=Vector3i(int(std::lround(p.x)),int(std::lround(p.y)),int(std::lround(-p.z)));
        if(trace())std::fprintf(stderr,"RGNOZZLE %u %u %u %u %.6f %.6f %.6f %.6f %.6f %.6f\n",
           unsigned(gameTime),unsigned(graphicsTime),s->id,worker->id,double(a.x),double(a.y),double(a.z),double(b.x),double(b.y),double(b.z));
        return true;
    }
    return false;
}
} // namespace wz_layers
#include "rgano_cap.h"
