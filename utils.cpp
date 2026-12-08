#include "utils.h"

#include <algorithm>
#include <ctime>
#include <cstdio>

bool is_selected(int id)
{
	return std::find(_selected_ids.begin(), _selected_ids.end(), id) != _selected_ids.end();
}

void toggle_selected(int id)
{
	auto it = std::find(_selected_ids.begin(), _selected_ids.end(), id);
	if (it == _selected_ids.end())
		_selected_ids.push_back(id);
	else
		_selected_ids.erase(it);
}

std::string format_date(time_t t)
{
	char buf[64];
	struct tm *tm_info = localtime(&t);
	if (!tm_info) return "";
	strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", tm_info);
	return std::string(buf);
}

std::string format_display_date(time_t t)
{
	struct tm *t_ptr = localtime(&t);
	if (!t_ptr) return "";
	struct tm t_tm = *t_ptr;

	time_t now = time(NULL);
	struct tm *now_ptr = localtime(&now);
	if (!now_ptr)
		return format_date(t);
	struct tm now_tm = *now_ptr;

	char time_buf[16];
	strftime(time_buf, sizeof(time_buf), "%H:%M", &t_tm);

	if (t_tm.tm_year == now_tm.tm_year && t_tm.tm_yday == now_tm.tm_yday)
		return std::string("Today, ") + time_buf;

	time_t yesterday = now - 86400;
	struct tm *y_ptr = localtime(&yesterday);
	if (y_ptr && t_tm.tm_year == y_ptr->tm_year && t_tm.tm_yday == y_ptr->tm_yday)
		return std::string("Yesterday, ") + time_buf;

	char date_buf[64];
	if (t_tm.tm_year == now_tm.tm_year)
		strftime(date_buf, sizeof(date_buf), "%b %d, %H:%M", &t_tm);
	else
		strftime(date_buf, sizeof(date_buf), "%b %d, %Y", &t_tm);
	return std::string(date_buf);
}

std::string html_escape(const std::string &in)
{
	std::string out;
	out.reserve(in.size());
	for (size_t i = 0; i < in.size(); i++)
	{
		char c = in[i];
		switch (c)
		{
		case '&': out += "&amp;"; break;
		case '<': out += "&lt;"; break;
		case '>': out += "&gt;"; break;
		case '"': out += "&quot;"; break;
		default: out += c; break;
		}
	}
	return out;
}

void draw_thick_line(int x1, int y1, int x2, int y2, int radius, int color)
{
	if (radius < 1) radius = 1;

	int dx = x2 - x1;
	int dy = y2 - y1;
	if (dx == 0 && dy == 0)
	{
		DrawCircle(x1, y1, radius, color);
		return;
	}

	if (std::abs(dx) >= std::abs(dy))
	{
		for (int off = -radius; off <= radius; off++)
		{
			DrawLineEx(x1, y1 + off, x2, y2 + off, color, 1);
		}
	}
	else
	{
		for (int off = -radius; off <= radius; off++)
		{
			DrawLineEx(x1 + off, y1, x2 + off, y2, color, 1);
		}
	}

	DrawCircle(x1, y1, radius, color);
	DrawCircle(x2, y2, radius, color);
}

void draw_stroke_segment(int x1, int y1, int x2, int y2, int radius, int color)
{
	if (radius < 1) radius = 1;
	const int cap = radius * 2 + 1;

	int dx = x2 - x1;
	int dy = y2 - y1;
	int adx = dx < 0 ? -dx : dx;
	int ady = dy < 0 ? -dy : dy;

	if (adx <= 1 && ady <= 1)
	{
		FillArea(x2 - radius, y2 - radius, cap, cap, color);
		return;
	}

	if (adx >= ady)
	{
		for (int off = -radius; off <= radius; off++)
			DrawLine(x1, y1 + off, x2, y2 + off, color);
	}
	else
	{
		for (int off = -radius; off <= radius; off++)
			DrawLine(x1 + off, y1, x2 + off, y2, color);
	}

	FillArea(x2 - radius, y2 - radius, cap, cap, color);
}
