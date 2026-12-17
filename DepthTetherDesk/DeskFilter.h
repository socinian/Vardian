#pragma once

// One Euro filter (Casiez, Roussel & Vogel, CHI 2012) for the head pose.
//
// A low-pass filter whose cutoff rises with speed: with the head still it
// smooths heavily, so thin text stops shimmering from sensor noise and pulse
// tremor; when the head turns the cutoff rises, so the picture doesn't lag.
//
//   cutoff = minCutoffHz + beta * speed (degrees per second)
//
// It works on the forward and up vectors (not on yaw/pitch/roll), so it has no
// trouble at the yaw wrap or looking straight up, and needs no convention for
// the angles. The speed is the angle the raw forward vector moved, itself
// smoothed at dCutoffHz as in the paper.

#include <DirectXMath.h>

#include <algorithm>
#include <cmath>

class OneEuroPose {
public:
    float minCutoffHz = 3.0f;
    float beta = 0.5f;      // per degree/second
    float dCutoffHz = 1.0f; // smoothing of the speed estimate

    void Reset() { started_ = false; }

    // raw forward/up in, filtered forward/up out (unit length, up at right
    // angles to forward). dt in seconds since the previous call.
    void Filter(DirectX::XMFLOAT3& forward, DirectX::XMFLOAT3& up, float dt)
    {
        using namespace DirectX;
        const XMVECTOR rawF = XMVector3Normalize(XMLoadFloat3(&forward));
        const XMVECTOR rawU = XMVector3Normalize(XMLoadFloat3(&up));
        if (!started_ || !(dt > 0.0f) || dt > 0.5f) {
            // First sample, or a long gap: start over from here.
            XMStoreFloat3(&f_, rawF);
            XMStoreFloat3(&u_, rawU);
            XMStoreFloat3(&prevF_, rawF);
            speed_ = 0.0f;
            started_ = true;
            return;
        }
        // Speed of the raw pose, then smoothed.
        const float moved = AngleDeg(rawF, XMLoadFloat3(&prevF_));
        XMStoreFloat3(&prevF_, rawF);
        speed_ += Alpha(dCutoffHz, dt) * (moved / dt - speed_);

        const float a = Alpha(minCutoffHz + beta * std::fabs(speed_), dt);
        XMVECTOR f = XMVector3Normalize(XMVectorLerp(XMLoadFloat3(&f_), rawF, a));
        XMVECTOR u = XMVectorLerp(XMLoadFloat3(&u_), rawU, a);
        u = XMVector3Normalize(u - f * XMVector3Dot(u, f)); // keep up at right angles to forward
        XMStoreFloat3(&f_, f);
        XMStoreFloat3(&u_, u);
        forward = f_;
        up = u_;
    }

    float speedDegPerSec() const { return speed_; }

    static float AngleDeg(DirectX::FXMVECTOR a, DirectX::FXMVECTOR b)
    {
        // atan2 of |a x b| and a . b stays precise for tiny angles, where acos
        // of a float dot product bottoms out near 0.02 degrees.
        const float s = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVector3Cross(a, b)));
        const float c = DirectX::XMVectorGetX(DirectX::XMVector3Dot(a, b));
        return DirectX::XMConvertToDegrees(std::atan2(s, c));
    }

private:
    static float Alpha(float cutoffHz, float dt)
    {
        const float tau = 1.0f / (2.0f * DirectX::XM_PI * std::max(cutoffHz, 0.001f));
        return 1.0f / (1.0f + tau / dt);
    }

    bool started_ = false;
    DirectX::XMFLOAT3 f_{ 0, 0, 1 }, u_{ 0, 1, 0 }, prevF_{ 0, 0, 1 };
    float speed_ = 0.0f;
};
