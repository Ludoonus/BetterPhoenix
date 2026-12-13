// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <cmath>
#include <numbers>

namespace bp::compat::panel {
// SVG endpoint-to-center conversion in the ellipse's local coordinates.
// Each arc becomes at most four cubics. Pin the first and last endpoints
// so adjacent commands remain connected after conversion to GDI+ floats.
inline bool arc(Gdiplus::GraphicsPath& path, Gdiplus::PointF from, Gdiplus::PointF to,
                double rx, double ry, double rotation, bool large, bool sweep) {
    using Gdiplus::PointF;
    if (from.X==to.X && from.Y==to.Y) return true;
    rx=std::abs(rx);
    ry=std::abs(ry);
    if (!rx || !ry) return path.AddLine(from,to)==Gdiplus::Ok;
    constexpr double pi=std::numbers::pi;
    const double angle=rotation*pi/180, cs=std::cos(angle), sn=std::sin(angle);
    const double dx=(from.X-to.X)*0.5, dy=(from.Y-to.Y)*0.5;
    double x=(cs*dx+sn*dy)/rx, y=(cs*dy-sn*dx)/ry;
    const double distance=std::hypot(x,y);
    if (!(distance>0)) return false;
    if (distance>1) {
        rx*=distance;
        ry*=distance;
        x/=distance;
        y/=distance;
    }
    if (rx>65536 || ry>65536) return false;
    const double k=(large==sweep ? -1 : 1)*std::sqrt(std::max(0.,1-distance*distance))/distance;
    const double ox=k*y, oy=-k*x;
    const double cx=(from.X+to.X)*0.5+cs*rx*ox-sn*ry*oy;
    const double cy=(from.Y+to.Y)*0.5+sn*rx*ox+cs*ry*oy;
    const double start=std::atan2(y-oy,x-ox);
    double span=std::atan2(-y-oy,-x-ox)-start;
    if (sweep && span<0) span+=2*pi;
    if (!sweep && span>0) span-=2*pi;
    if (!std::isfinite(span)) return false;
    const int pieces=std::clamp(static_cast<int>(std::ceil(std::abs(span)*2/pi)),1,4);
    const double step=span/pieces, bend=4./3*std::tan(step/4);
    const auto point=[&](double t,double tangent) {
        const double a=rx*(std::cos(t)-tangent*std::sin(t));
        const double b=ry*(std::sin(t)+tangent*std::cos(t));
        return PointF(static_cast<float>(cx+cs*a-sn*b),static_cast<float>(cy+sn*a+cs*b));
    };
    for (int n=0;n<pieces;n++) {
        const double t=start+n*step;
        const auto end=n+1==pieces ? to : point(t+step,0);
        if (path.AddBezier(from,point(t,bend),point(t+step,-bend),end)!=Gdiplus::Ok) return false;
        from=end;
    }
    return true;
}
} // namespace bp::compat::panel
