#include "spaces/SphericalSpace.h"
#include "projections/OrthogonalProjection.h"
#include "io/Config.h"

#include <cmath>
#include <limits>
#include <stdexcept>

namespace {
using namespace gd;
using Limits = std::numeric_limits<ld>;
constexpr ld eps = Limits::epsilon(), eta = Limits::denorm_min();
const ld pi = std::acos(-1.0L);
const Pt x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
const SphericalSpace sphere(2);

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("line " + std::to_string(__LINE__) + ": " #expr); } while (false)

template<class Error = SpaceError, class F>
void expectError(F f) {
        try {
                f();
        } catch (const Error&) {
                return;
        }
        throw std::runtime_error("expected exception");
}

ld norm(const Pt& v) {
        ld res = 0;
        for (ld t : v) res = std::hypot(res, t);
        return res;
}

ld dot(const Pt& a, const Pt& b) {
        ld res = 0;
        for (size_t i = 0; i < a.size(); i++) res += a[i] * b[i];
        return res;
}

bool close(const Pt& a, const Pt& b) {
        return a.size() == b.size() && norm(a - b) <= 128 * a.size() * eps * std::max(1.0L, norm(b));
}

void checkDomain() {
        auto s = createSpace("spherical", 2);
        CHECK(s->dimension() == 3 && s->name() == "spherical" && !s->hasCartesianFrame());
        for (int dim : {0, -1, INT32_MAX}) expectError([&]{ createSpace("spherical", dim); });
        ld max = Limits::max();
        for (Pt p : std::vector<Pt>{{}, {1, 0}, {2, 0, 0}, {0, 0, 0}, {max, max, 0},
                                    {NAN, 1, 0}, {INFINITY, 0, 0}, {-INFINITY, 0, 0}}) {
                CHECK(!s->isValid(p));
                expectError([&]{ s->dist(x, p); });
                expectError([&]{ s->logMap(p, y); });
        }
        expectError([&]{ s->norm({1, 2}); });
        expectError([&]{ s->norm({max, max, 0}); });
        expectError([&]{ s->expMap(x, x); });
        expectError([&]{ s->tangentProd(x, y, {0, NAN, 1}); });
        expectError([&]{ s->tangentNorm(x, {0, 1}); });
        expectError([&]{ s->transport(x, y, x); });
        expectError([&]{ s->normalizePoint(x, {1, 2}); });
        expectError([&]{ s->normalizePoint({0, 0, 0}, {1, 2, 3}); });
        expectError([&]{ s->volume({1, 2}); });
        ld t = std::sqrt(0.5L);
        for (ld h : {eta, max})
                CHECK(close(s->normalizePoint({h,h,0}, {1,2,3}), {t,t,0}));
        Pt drift = x * (1 + eps);
        CHECK(s->isValid(drift) && s->expMap(drift, Pt(3)) == drift);
        CHECK(s->dist(drift, x) == 0 && s->logMap(x, drift) == Pt(3));
        CHECK(s->isValid(s->expMap(drift, y * eta)));
        CHECK(close(s->expMap(x, y + x * eps), s->expMap(x, y)));
        expectError([&]{ s->tangentProd(x, (y + x * eps) - y, y); });

        SphericalSpace s3(3);
        Pt base{1,0,0,0}, u{0,max/2,max/2,1}, v{0,max/2,-max/2,1};
        expectError([&]{ s3.tangentProd(base, u, v); });
        expectError([&]{ s3.tangentProd(base, u, u); });
        ld big = std::scalbn(1.0L, Limits::max_exponent/2 + 1);
        u = {0,big,big,0};
        v = {0,big,-big,0};
        CHECK(s3.tangentProd(base, u, v) == 0);
        expectError([&]{ s3.tangentProd(base, u, u); });
}

void checkSpecialPairs() {
        CHECK(sphere.dist(x, y) == pi/2);
        CHECK(close(sphere.logMap(x, y), y * (pi/2)));
        CHECK(close(sphere.transport(x, y, y), x * -1));
        CHECK(close(sphere.transport(x, y, z), z));
        CHECK(sphere.transport(x, x, y) == y);
        CHECK(sphere.transport(x, y, Pt(3)) == Pt(3));
        CHECK(sphere.dist(x, x * -1) == pi);
        expectError([&]{ sphere.logMap(x, x * -1); });
        expectError([&]{ sphere.transport(x, x * -1, Pt(3)); });
        ld tiny = std::sqrt(Limits::min());
        for (ld h : {std::sqrt(eps), eps, eps/4, eps*eps, eta,
                     tiny, std::nextafter(tiny, 0.0L), std::nextafter(tiny, 1.0L)}) {
                Pt b{1,h,0}, c{-1,h,0};
                ld d = std::atan(h);
                CHECK(std::abs(sphere.dist(x, b) - d) <= 384*eps*d + 2*eta);
                CHECK(norm(sphere.logMap(x, b) - y*d) <= 384*eps*d + 4*eta);
                CHECK(close(sphere.logMap(x, c), y*(pi - d)));
                CHECK(close(sphere.transport(x, c, y), {-h,-1,0}));
                CHECK(sphere.transport(x, y, y*h) == x*(-h));
        }
        CHECK(sphere.transport(x, y, {0,1,eta}) == Pt({-1,0,eta}));

        SphericalSpace circle(1);
        ld t = std::sqrt(0.5L), u = std::nextafter(t, 1.0L);
        ld angle = std::atan2(u-t, u+t);
        Pt a{t,t}, b{t,u};
        CHECK(std::abs(circle.dist(a,b) - angle) <= 256*eps*angle);
        CHECK(norm(circle.logMap(a,b) - Pt{-t,t}*angle) <= 256*eps*angle);
        CHECK(close(circle.logMap(a,b*(-1)), Pt{t,-t}*(pi-angle)));
        CHECK(circle.transport({1,0},{0,1},{0,eta}) == Pt({-eta,0}));
        expectError([&]{ circle.transport({1,0},{0.6L,0.8L},{0,eta}); });
        expectError([&]{ circle.logMap(a,a*(-1)); });

        SphericalSpace s9(9);
        Pt p(10, 1.0L/3), e(10);
        p[9] = 0;
        e[9] = 1;
        CHECK(s9.dist(p, p + e*eta) == eta);
        CHECK(close(s9.logMap(p, e*eta - p), e*pi));
        for (int k : {550, (Limits::digits - Limits::min_exponent)/2 + 14}) {
                ld h = std::scalbn(1.0L, -k);
                Pt a{1,h,0}, b{1,-h,0};
                CHECK(std::abs(sphere.dist(a,b) - 2*std::atan(h)) <= 768*eps*h);
                CHECK(std::abs(sphere.logMap(a, b*(-1))[0] + pi*h) <= 384*eps*pi*h);
        }
        for (ld step : {0.0L, eps, std::sqrt(eps), pi/2, pi, 1.5L*pi, 2*pi, std::scalbn(1.0L, Limits::digits)})
                CHECK(close(sphere.expMap(x, y*step), {std::cos(step),std::sin(step),0}));
        Pt pos = x, velocity = y * 0.01L;
        for (int i = 0; i < 4096; i++) {
                Pt next = sphere.expMap(pos, velocity);
                CHECK(sphere.isValid(next));
                velocity = sphere.transport(pos, next, velocity);
                pos = next;
        }
        CHECK(norm(pos - Pt{std::cos(40.96L),std::sin(40.96L),0}) < 1000000*eps);
}

void checkGeometry() {
        for (int n : {1,2,3,7,9,31}) {
                SphericalSpace s(n);
                ld tol = 128*(n+1)*eps;
                for (unsigned seed : {1, 42, 123}) {
                        std::mt19937 rng(seed);
                        for (int i = 0; i < 32; i++) {
                                Pt a = s.randomPoint(rng), b = s.randomPoint(rng), c = s.randomPoint(rng);
                                CHECK(s.isValid(a) && s.isValid(b) && s.isValid(c));
                                ld d = s.dist(a,b);
                                CHECK(std::abs(d - 2*std::atan2(norm(a-b),norm(a+b))) <= tol);
                                CHECK(std::abs(d - s.dist(b,a)) <= tol);
                                CHECK(d <= s.dist(a,c) + s.dist(b,c) + tol);
                                Pt log = s.logMap(a,b);
                                CHECK(std::abs(s.tangentNorm(a,log) - d) <= tol);
                                CHECK(close(s.expMap(a,log), b));
                                Pt v = s.logMap(a,c);
                                v = v / norm(v);
                                CHECK(close(s.logMap(a,s.expMap(a,v)), v));
                                Pt w = s.transport(a,b,v), l = s.transport(a,b,log);
                                CHECK(std::abs(s.tangentNorm(b,w) - 1) <= tol);
                                CHECK(std::abs(s.tangentProd(b,w,l) - s.tangentProd(a,v,log)) <= tol);
                                CHECK(close(l, s.logMap(b,a)*(-1)));
                                CHECK(close(s.transport(b,a,w), v));
                                // Избегаем потери касательности при вычитании почти равных векторов.
                                ld sign = dot(v,log) < 0 ? -1 : 1;
                                CHECK(close(s.transport(a,b,v+log*sign), w+l*sign));
                                if (dot(a,b) >= -0.5L)
                                        CHECK(close(w, v - (a+b)*(dot(v,b)/(1+dot(a,b)))));
                                if (d < pi/4 || d > 3*pi/4) continue;
                                auto rotate = [](Pt p) {
                                        ld h = std::sqrt(0.5L), first = p[0];
                                        p[0] = (first - p[1])*h;
                                        p[1] = (first + p[1])*h;
                                        return p;
                                };
                                CHECK(close(rotate(log), s.logMap(rotate(a), rotate(b))));
                                CHECK(close(rotate(w), s.transport(rotate(a), rotate(b), rotate(v))));
                                ld h = std::cbrt(eps);
                                ld diff = s.dist(s.expMap(a,v*h), b) - s.dist(s.expMap(a,v*(-h)), b);
                                CHECK(std::abs(diff/(2*h) + dot(log,v)/d) <= 128*h*h);
                        }
                }
        }
}

void checkMeasure() {
        ld volume[2] = {2, 2*pi};
        for (int n = 1; n <= 31; n++) {
                SphericalSpace s(n);
                if (n > 1) volume[n%2] *= 2*pi/(n-1);
                ld ref = volume[n%2], res = s.volume(std::vector<int32_t>(n+1, 5));
                CHECK(std::abs(res/ref - 1) <= 128*(n+1)*eps*(1 + std::abs(std::log(ref))));
                CHECK(res == s.volume(std::vector<int32_t>(n+1, 0)));
        }
        int zero = Limits::digits == 53 ? 455 : Limits::digits == 64 ? 4151 : 4162;
        auto measure = [](int n) { return SphericalSpace(n).volume(std::vector<int32_t>(n+1)); };
        CHECK(std::fpclassify(measure(zero-1)) == FP_SUBNORMAL);
        expectError([&]{ measure(zero); });

        std::mt19937 rng(42);
        constexpr int count = 65536;
        ld mean[3]{}, second[3][3]{}, fourth[3]{};
        for (int i = 0; i < count; i++) {
                Pt p = sphere.randomPoint(rng);
                CHECK(sphere.isValid(p));
                for (int j = 0; j < 3; j++) {
                        mean[j] += p[j];
                        fourth[j] += p[j]*p[j]*p[j]*p[j];
                        for (int k = 0; k < 3; k++) second[j][k] += p[j]*p[k];
                }
        }
        for (int j = 0; j < 3; j++) {
                CHECK(std::abs(mean[j]/count) < 7/std::sqrt(3*count));
                CHECK(std::abs(fourth[j]/count - 0.2L) < 7*std::sqrt((1.0L/9 - 0.04L)/count));
                for (int k = 0; k < 3; k++)
                        CHECK(std::abs(second[j][k]/count - (j==k)/3.0L) < 7/std::sqrt(5*count));
        }
}

void checkCrossings() {
        auto cross = [](const Pt& a, const Pt& b, const Pt& c, const Pt& d) {
                return sphere.areGeodesicSegmentsCrossing(a,b,c,d);
        };
        auto check = [&](Pt a, Pt b, Pt c, Pt d, bool expected) {
                for (int i = 0; i < 4; i++) {
                        CHECK(cross(a,b,c,d) == expected);
                        CHECK(cross(c,d,a,b) == expected);
                        std::swap(a,b);
                        if (i == 1) std::swap(c,d);
                }
        };
        ld h = std::sqrt(0.5L);
        Pt a{h,-h,0}, b{h,h,0}, c{h,0,-h}, d{h,0,h};
        check(a,b,c,d,true);
        check(a,b,c*(-1),d*(-1),false);
        check(a,b,b,y,false);
        check(a,b,x,y,true);
        check(a,b,x,z,true);
        check(a,b,a*(-1),b*(-1),false);
        check(a,b,x,x,true);
        check(a,b,y,y,false);
        check(x,x,y,y,false);
        for (ld v : {eta,-eta}) check(a,b,{1,0,v},{1,0,v},false);
        expectError([&]{ cross(x,x*(-1),x,y); });
        expectError([&]{ cross(x,y,z,{0,0}); });
        expectError([&]{ SphericalSpace(1).areGeodesicSegmentsCrossing({1,0},{0,1},{1,0},{0,1}); });

        auto coplanar = [&](ld q) {
                Pt p{1,q/2,q/2};
                return cross({1,q,0},{1,0,q},p,p);
        };
#ifdef __SIZEOF_INT128__
        if (Limits::digits <= 64) CHECK(coplanar(0x1p-39L));
#endif
        expectError([&]{ coplanar(eps/2); });

        // В проекции 01 C попадает внутрь конуса AB, в проекции 02 — снаружи.
        ld t = 0.5L, delta = eps/4;
        a = {t,t-delta,h};
        b = {-t+delta,-t+2*delta,h};
        c = {delta,delta,-1};
        for (int i = 0; i < 3; i++) {
                check(a,b,c,c,false);
                check(a,b,c,i == 0 ? x : i == 1 ? z : y,false);
                for (Pt* p : {&a,&b,&c}) std::rotate(p->begin(),p->begin()+1,p->end());
        }
}

void checkPipeline() {
        auto parse = [](std::vector<std::string> args) {
                std::vector<char*> argv;
                for (auto& arg : args) argv.push_back(arg.data());
                return parseArgs(argv.size(), argv.data());
        };
        for (auto value : {"2.5","2x","2147483648","2147483647","-1","0"," 2","+-2",""})
                expectError<ConfigError>([&]{ parse({"gd","--dim",value,"--space","spherical"}); });
        CHECK(parse({"gd","--dim","+2","--space","spherical"}).projectionName == "orthogonal");
        CHECK(parse({"gd"}).initialPlacementName == "zero");
        CHECK(parse({"gd","--space","hyperbolic"}).projectionName == "poincare");

        Graph one(1), empty(0);
        Embedding emb(one, 3);
        OrthogonalProjection proj;
        expectError<ProjectionError>([&]{ proj.project(emb,sphere,{10,10},2); });
        emb.setPos(0, Pt(3));
        expectError<ProjectionError>([&]{ proj.project(emb,sphere,{10,10},2); });
        emb.setPos(0, x);
        for (int f : {-1,0,4}) expectError<ProjectionError>([&]{ proj.project(emb,sphere,{10,10},f); });
        expectError<ProjectionError>([&]{ proj.project(Embedding(one,2),sphere,{10,10},2); });
        CHECK(proj.project(Embedding(empty,3),sphere,{10,10},2).embedding.size() == 0);
        CHECK(proj.project(emb,sphere,{10,10},2).embedding.getCoord(0) == Pt(2));
}

} // namespace

int main() {
        checkDomain();
        checkSpecialPairs();
        checkGeometry();
        checkMeasure();
        checkCrossings();
        checkPipeline();
}
