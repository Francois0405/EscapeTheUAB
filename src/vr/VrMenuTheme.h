#pragma once

// Original vector icons and semantic metadata. Uses no external icon font or
// texture; coordinates are normalized, rendered through the existing canvas.
#include <array>
#include <string_view>

namespace vr::menu::theme {
	enum class Icon { Play, Settings, Network, Controls, Exit, Back, Headset, Display, Audio, Access, Watch, Arrow };
	struct Segment { float x0{}, y0{}, x1{}, y1{}; };
	struct Glyph { std::array<Segment,16> lines{}; std::size_t count{}; };
	constexpr Glyph GlyphFor(Icon icon)
	{
		Glyph g;
		const auto l = [&](float x0,float y0,float x1,float y1){g.lines[g.count++]={x0,y0,x1,y1};};
		const auto box = [&](float x0,float y0,float x1,float y1){
			l(x0,y0,x1,y0); l(x1,y0,x1,y1); l(x1,y1,x0,y1); l(x0,y1,x0,y0);
		};
		switch(icon) {
			case Icon::Play: l(-.45f,-.7f,.65f,0); l(.65f,0,-.45f,.7f); l(-.45f,.7f,-.45f,-.7f); break;
			case Icon::Settings:
				l(-.75f,-.55f,.75f,-.55f); l(-.3f,-.78f,-.3f,-.32f);
				l(-.75f,0,.75f,0); l(.35f,-.23f,.35f,.23f);
				l(-.75f,.55f,.75f,.55f); l(-.1f,.32f,-.1f,.78f); break;
			case Icon::Network:
				box(-.22f,-.78f,.22f,-.34f); box(-.8f,.34f,-.36f,.78f); box(.36f,.34f,.8f,.78f);
				l(0,-.34f,0,.03f); l(0,.03f,-.58f,.34f); l(0,.03f,.58f,.34f);
				break;
			case Icon::Controls:
				l(-.7f,-.45f,.7f,-.45f); l(.7f,-.45f,.88f,.5f);
				l(.88f,.5f,.5f,.7f); l(.5f,.7f,.2f,.2f); l(.2f,.2f,-.2f,.2f);
				l(-.2f,.2f,-.5f,.7f); l(-.5f,.7f,-.88f,.5f); l(-.88f,.5f,-.7f,-.45f);
				l(-.62f,-.12f,-.25f,-.12f); l(-.435f,-.3f,-.435f,.06f);
				l(.37f,-.06f,.51f,-.06f); l(.54f,-.24f,.68f,-.24f); break;
			case Icon::Exit: l(.1f,-.75f,-.65f,-.75f); l(-.65f,-.75f,-.65f,.75f); l(-.65f,.75f,.1f,.75f);
				l(-.25f,0,.75f,0); l(.35f,-.4f,.75f,0); l(.75f,0,.35f,.4f); break;
			case Icon::Back: l(.7f,0,-.7f,0); l(-.7f,0,-.12f,-.55f); l(-.7f,0,-.12f,.55f); break;
			case Icon::Headset: box(-.8f,-.5f,.8f,.45f); l(-.8f,-.1f,-1,-.1f); l(.8f,-.1f,1,-.1f);
				l(-.35f,.1f,-.12f,.1f); l(.12f,.1f,.35f,.1f); break;
			case Icon::Display: box(-.85f,-.6f,.85f,.48f); l(0,.48f,0,.8f); l(-.45f,.8f,.45f,.8f); break;
			case Icon::Audio: l(-.8f,-.26f,-.37f,-.26f); l(-.37f,-.26f,.13f,-.7f); l(.13f,-.7f,.13f,.7f);
				l(.13f,.7f,-.37f,.26f); l(-.37f,.26f,-.8f,.26f); l(-.8f,.26f,-.8f,-.26f);
				l(.45f,-.38f,.66f,0); l(.66f,0,.45f,.38f); break;
			case Icon::Access: l(-.7f,-.35f,.7f,-.35f); l(0,-.35f,0,.2f);
				l(0,.2f,-.5f,.8f); l(0,.2f,.5f,.8f); box(-.16f,-.9f,.16f,-.58f); break;
			case Icon::Watch: box(-.62f,-.55f,.62f,.55f); l(-.3f,-.55f,-.3f,-.9f); l(.3f,-.55f,.3f,-.9f);
				l(-.3f,.55f,-.3f,.9f); l(.3f,.55f,.3f,.9f); l(0,-.28f,0,0); l(0,0,.27f,.14f); break;
			default: l(-.3f,-.55f,.25f,0); l(.25f,0,-.3f,.55f); break;
		}
		return g;
	}
	constexpr Icon IconFor(std::string_view id)
	{
		if (id=="resume") return Icon::Play;
		if (id=="settings") return Icon::Settings;
		if (id=="multiplayer" || id.starts_with("net.")) return Icon::Network;
		if (id=="controls") return Icon::Controls;
		if (id=="quit" || id=="quit.yes") return Icon::Exit;
		if (id=="back" || id=="quit.no") return Icon::Back;
		if (id=="settings.vr" || id=="vr.recenter") return Icon::Headset;
		if (id=="settings.graphics") return Icon::Display;
		if (id=="settings.audio") return Icon::Audio;
		if (id=="settings.access" || id=="acc.tutorial.reset") return Icon::Access;
		if (id=="settings.watch") return Icon::Watch;
		return Icon::Arrow;
	}
	constexpr const char* Description(std::string_view id)
	{
		if(id=="resume") return "Regresar a la partida";
		if(id=="notes") return "Las notas que ya has encontrado";
		if(id=="settings") return "Confort, imagen, audio y accesibilidad";
		if(id=="multiplayer") return "Crear o conectar a una partida LAN";
		if(id=="controls") return "Mandos, movimiento e interacción";
		if(id=="quit") return "Volver al inicio del visor";
		return "";
	}
}
