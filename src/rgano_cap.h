// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace gfx_api
{
using RgLayerPipeline=pipeline_state_helper<
    rasterizer_state<REND_OPAQUE,DEPTH_CMP_LEQ_WRT_ON,255,
                     polygon_offset::disabled,stencil_mode::stencil_disabled,cull_mode::none>,
    primitive_type::triangles,index_type::u16,
    std::tuple<constant_buffer_type<SHADER_GENERIC_COLOR>>,
    std::tuple<vertex_buffer_description<12,vertex_attribute_input_rate::vertex,
               vertex_attribute_description<position,vertex_attribute_type::float3,0>>>,
    notexture,SHADER_GENERIC_COLOR>;
}
namespace wz_layers
{
struct Batch
{
    std::vector<V> data;
    void quad(V a,V b,V c,V d)
    {
        data.insert(data.end(),{a,b,c,c,d,a});
    }
    void send(const glm::mat4 &m,glm::vec4 colour)const
    {
        if(data.empty())return;
        static_assert(sizeof(V)==3*sizeof(float),"Packed GPU positions");
        auto &pipe=gfx_api::RgLayerPipeline::get();
        pipe.bind();
        pipe.bind_constants({m,glm::vec2(0),glm::vec2(0),colour});
        gfx_api::context::get().bind_streamed_vertex_buffers(data.data(),data.size()*sizeof(V));
        pipe.draw(unsigned(data.size()),0);
        gfx_api::context::get().disable_all_vertex_buffers();
    }
};
static bool cell(const Model &m,int x,int y,int z)
{
    if(x<0||z<0||y<0||x>=N||z>=N||y>=N)return false;
    unsigned k=morton(unsigned(x),unsigned(y),unsigned(z));
    return (m.bits[k/8]&(128u>>(k%8)))!=0;
}
// Record-callback only: called from recordScenePass (via
// display3d_recordRganoCaps) after opaque mesh drawing, before the
// construction beams. Uses the scene perspective/view from the frame
// context, not the UI projection the 02.3 drawTiles-era code used.
static void caps(const glm::mat4 &perspective,const glm::mat4 &view)
{
    for(const auto &job:jobs)
    {
        const auto &model=*job.model;
        auto &b=model.bands[job.band];
        auto transform=perspective*view*job.transform;
        Batch below,side,front,steel,plate,groove,hot,tip;
        // Temporary top of the completed layer, hidden as the new rows cover it.
        if(job.band>0)
        {
            for(const auto &s:model.bands[job.band-1].path)
                below.quad(s.l0,s.r0,s.r1,s.l1);
        }
        for(size_t i=0;i<=job.stroke;++i)
        {
            const Stroke &s=b.path[i];
            const float t=i<job.stroke?1.f:job.amount;
            V a=s.at(0,0), c=s.at(0,1), d=s.at(t,0),e=s.at(t,1);
            auto lower=[&](V v){v.y=b.low-.025f;return v;};
            // Seal the inclined cut, including an advancing vertical front.
            side.quad(a,d,lower(d),lower(a));
            side.quad(c,e,lower(e),lower(c));
            side.quad(a,c,lower(c),lower(a));
            front.quad(d,e,lower(e),lower(d));
            int x=std::min(N-1,std::max(0,int((((a.x+c.x+d.x+e.x)*.25f)-model.lo.x)*N/(model.hi.x-model.lo.x))));
            bool outer=!cell(model,x,job.band,s.row-1)||!cell(model,x,job.band,s.row+1);
            auto &row=((s.row+job.band)%2==0||outer)?steel:plate;
            const float ridge=std::min(.14f,.51f/std::max(.01f,c.z-a.z));
            groove.quad(a,d,s.at(t,ridge),s.at(0,ridge));
            row.quad(s.at(0,ridge),s.at(t,ridge),e,c);
            if(i==job.stroke&&!gamePaused())
            {
                float len=std::max(.01f,glm::length(s.at(1,.5f)-s.at(0,.5f)));
                float u=std::max(0.f,t-13.f/len),v=std::max(0.f,t-3.f/len);
                V lift(0,.045f,0);
                hot.quad(s.at(u,.09f)+lift,s.at(v,.09f)+lift,s.at(v,.91f)+lift,s.at(u,.91f)+lift);
                tip.quad(s.at(v,.16f)+lift,d+(e-d)*.16f+lift,d+(e-d)*.84f+lift,s.at(v,.84f)+lift);
            }
        }
        below.send(transform,{.20f,.25f,.27f,1.f});
        side.send(transform,{.14f,.23f,.27f,1.f});
        front.send(transform,{.16f,.34f,.39f,1.f});
        groove.send(transform,{.19f,.30f,.34f,1.f});
        steel.send(transform,{.37f,.51f,.53f,1.f});
        plate.send(transform,{.34f,.46f,.49f,1.f});
        hot.send(transform,{.16f,.82f,.91f,1.f});
        tip.send(transform,{1.f,.84f,.40f,1.f});
    }
}
}
