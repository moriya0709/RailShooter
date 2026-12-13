#include "Particle.hlsli"

// EmitParticle.CS.hlsl の Emitter と同じレイアウト。親の現在位置とIDを使う。
cbuffer FollowData : register(b0)
{
    float4 color;
    float2 uvScale;
    float2 uvOffset;

    float3 translate;
    float pad1;
    float3 scale;
    float pad2;
    float3 rotate;
    float pad3;
    int3 isRandPosition;
    float pad5;
    int3 isRandScale;
    float pad6;
    int3 isRandRotate;
    float pad7;
    int3 isRandVelocity;
    float pad8;
    int3 isScaleChange;
    float pad9;

    int4 isColorChange;
    float4 finalColor;

    float lifeTime;
    float currentTime;
    float colorChangeSpeed;
    float scaleAdd;

    float emissive;
    float2 uvScrollSpeed;
    int isBillboard;

    int useNoise;
    float3 burnColor;

    int count;
    float frequency;
    float frequencyTime;
    int isInfiniteLifetime;

    float2 randPosition;
    float2 randScale;
    float2 randRotate;
    float2 randVelocity;
    float2 randLifeTime;
    float2 pad12;

    int followsParent;
    uint emitterId;
    float2 pad13;

    float3 parentRotation;
    float pad14;
};

RWStructuredBuffer<Particle> gParticles : register(u0);
RWStructuredBuffer<uint> gFreeListIndex : register(u1);
RWStructuredBuffer<uint> gFreeList : register(u2);

[numthreads(1024, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    const uint index = DTid.x;
    if (index >= 4096)
        return;

    if (gParticles[index].isActive == 0 ||
        gParticles[index].emitterId != emitterId)
        return;

    // 親が移動した量だけを加えるため、粒子自身の速度・ランダム移動は保たれる。
    // エミッタ側の Follow Parent をONにした時点で、既に発生済みの同エミッタ粒子にも反映する。
    const float3 parentDelta = translate - gParticles[index].followEmitterPosition;
    gParticles[index].translate += parentDelta;
    gParticles[index].followEmitterPosition = translate;

    // 親が回転した分を粒子のローカル回転へ加算する。
    const float3 parentRotationDelta = parentRotation - gParticles[index].followEmitterRotation;
    gParticles[index].rotate += parentRotationDelta;
    gParticles[index].followEmitterRotation = parentRotation;
}
