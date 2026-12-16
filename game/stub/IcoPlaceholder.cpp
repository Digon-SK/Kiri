// Version publica del placeholder privado del jugador: no hay modelo, asi que IcoModel::get() devuelve
// nullptr y Samurai usa siempre el personaje propio. El resto solo existe para que enlace.
#include "IcoPlaceholder.h"

namespace game {

const IcoModel* IcoModel::get(Renderer&) { return nullptr; }
int IcoModel::bone(const char*) const { return -1; }
const IcoModel::Clip* IcoModel::clip(const char*) const { return nullptr; }
void IcoModel::sample(const Clip&, float, bool, IcoLocal&) const {}
void IcoModel::blend(IcoLocal&, const IcoLocal&, float, u32) {}
void IcoModel::rest(IcoLocal&) const {}
void IcoModel::fk(const IcoLocal&, const dvec3&, float, IcoWorld&) const {}
void IcoModel::skinMatrices(const IcoWorld&, const dvec3&, mat4*, IcoCloth*, float) const {}
void IcoModel::toHuman(const IcoWorld&, SkeletonWorld&) const {}
void IcoModel::fromHuman(const SkeletonWorld&, const IcoLocal&, IcoWorld&) const {}
vec3 IcoModel::stickDirection(const IcoWorld&) const { return vec3(0.0f, 0.0f, -1.0f); }
dvec3 IcoModel::handPoint(const IcoWorld&) const { return dvec3(0.0); }
float IcoPuppet::update(const Drive&, float, IcoLocal&) { return 1.0f; }

} // namespace game
