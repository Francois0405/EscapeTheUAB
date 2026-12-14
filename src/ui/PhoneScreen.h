#pragma once

// Content of the player's phone screen while it has a notification. Painted once per input device into a
// texture that the desktop renderer lays over the screen of the 3D phone; nothing is drawn on the 2D HUD.

#include <GL/glew.h>
#include <cfloat>
#include <cstdio>

#include "imgui.h"
#include "imgui_impl_opengl3.h"

namespace ui::phone_screen
{
	constexpr int Width = 256, Height = 512;   // the screen of Phone.obj is 1:2

	inline void Paint(ImDrawList& list, ImFont* font, bool gamepad)
	{
		const auto centred = [&](const char* text, float size, float y, ImU32 colour) {
			const float width = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text).x;
			list.AddText(font, size, ImVec2((Width - width) * 0.5f, y), colour, text);
		};
		const ImU32 white = IM_COL32(238, 242, 250, 255), ink = IM_COL32(16, 20, 30, 255),
			muted = IM_COL32(92, 100, 118, 255);

		// Lit wallpaper and status bar.
		list.AddRectFilled(ImVec2(0, 0), ImVec2(Width, Height), IM_COL32(28, 46, 84, 255), 22.0f);
		list.AddText(font, 30.0f, ImVec2(18, 10), white, "03:17");
		for (int bar = 0; bar < 4; ++bar)
			list.AddRectFilled(ImVec2(160.0f + bar * 9.0f, 34.0f - bar * 5.0f), ImVec2(166.0f + bar * 9.0f, 36.0f), white);
		list.AddRect(ImVec2(204, 18), ImVec2(236, 34), white, 3.0f, 0, 2.0f);
		list.AddRectFilled(ImVec2(207, 21), ImVec2(219, 31), white);
		list.AddRectFilled(ImVec2(237, 22), ImVec2(240, 30), white);

		// Notification card.
		list.AddRectFilled(ImVec2(8, 62), ImVec2(248, 448), IM_COL32(236, 239, 246, 255), 20.0f);
		list.AddRectFilled(ImVec2(22, 78), ImVec2(50, 106), IM_COL32(240, 176, 48, 255), 7.0f);
		list.AddTriangleFilled(ImVec2(38, 82), ImVec2(29, 94), ImVec2(36, 94), ink);
		list.AddTriangleFilled(ImVec2(34, 102), ImVec2(43, 90), ImVec2(36, 90), ink);
		list.AddText(font, 30.0f, ImVec2(60, 77), muted, "ahora");

		centred("Enciende", 60.0f, 124.0f, ink);
		centred("la linterna", 52.0f, 184.0f, ink);

		// The control of the active device.
		centred("Pulsa", 40.0f, 262.0f, muted);
		const ImVec2 key(Width * 0.5f, 370.0f);
		if (gamepad)
		{
			list.AddCircleFilled(key, 58.0f, IM_COL32(36, 40, 52, 255), 40);
			const ImU32 green = IM_COL32(64, 226, 160, 255);
			list.AddTriangle(ImVec2(key.x, key.y - 34.0f), ImVec2(key.x + 31.0f, key.y + 20.0f),
				ImVec2(key.x - 31.0f, key.y + 20.0f), green, 8.0f);
		}
		else
		{
			list.AddRectFilled(ImVec2(key.x - 56, key.y - 56), ImVec2(key.x + 56, key.y + 56), IM_COL32(36, 40, 52, 255), 16.0f);
			const float width = font->CalcTextSizeA(96.0f, FLT_MAX, 0.0f, "F").x;
			list.AddText(font, 96.0f, ImVec2(key.x - width * 0.5f, key.y - 50.0f), white, "F");
		}

		// Home indicator.
		list.AddRectFilled(ImVec2(80, 488), ImVec2(176, 495), white, 3.0f);
	}

	// Call between ImGui::NewFrame and the end of the frame, with the GL context current. Returns the texture,
	// or 0 if it could not be created.
	inline GLuint Texture(ImFont* font, bool gamepad)
	{
		static GLuint texture = 0, framebuffer = 0;
		static int painted = -1;
		if (painted == (gamepad ? 1 : 0)) return texture;
		if (!font) font = ImGui::GetFont();

		GLint previousFramebuffer = 0, previousTexture = 0;
		GLfloat previousClear[4] = {};
		GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
		glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFramebuffer);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
		glGetFloatv(GL_COLOR_CLEAR_VALUE, previousClear);

		if (!texture)
		{
			glGenTextures(1, &texture);
			glBindTexture(GL_TEXTURE_2D, texture);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, Width, Height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			glGenFramebuffers(1, &framebuffer);
			glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
		}
		glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE)
		{
			glDisable(GL_SCISSOR_TEST);
			glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
			glClear(GL_COLOR_BUFFER_BIT);

			ImDrawList list(ImGui::GetDrawListSharedData());
			list._ResetForNewFrame();
			list.PushTextureID(font->ContainerAtlas->TexID);
			list.PushClipRect(ImVec2(0, 0), ImVec2(Width, Height));
			Paint(list, font, gamepad);
			ImDrawList* lists[] = { &list };
			ImDrawData data;
			data.Valid = true;
			data.CmdLists = lists;
			data.CmdListsCount = 1;
			data.TotalVtxCount = list.VtxBuffer.Size;
			data.TotalIdxCount = list.IdxBuffer.Size;
			data.DisplaySize = ImVec2(Width, Height);
			data.FramebufferScale = ImVec2(1.0f, 1.0f);
			ImGui_ImplOpenGL3_RenderDrawData(&data);

			glBindTexture(GL_TEXTURE_2D, texture);
			glGenerateMipmap(GL_TEXTURE_2D);
			painted = gamepad ? 1 : 0;
		}
		else std::fprintf(stderr, "No se pudo preparar la pantalla del movil.\n");

		glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previousFramebuffer));
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
		glClearColor(previousClear[0], previousClear[1], previousClear[2], previousClear[3]);
		if (scissor) glEnable(GL_SCISSOR_TEST);
		return painted < 0 ? 0 : texture;
	}
}
