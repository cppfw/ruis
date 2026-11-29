/*
ruis - GUI framework

Copyright (C) 2012-2026  Ivan Gagis <igagis@gmail.com>

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program. If not, see <http://www.gnu.org/licenses/>.
*/

/* ================ LICENSE END ================ */

#include "renderer.hpp"

#include <rasterimage/image_variant.hpp>

using namespace ruis::render;

renderer::renderer(
	utki::shared_ref<ruis::render::context> rendering_context, //
	utki::shared_ref<const ruis::render::factory::shaders> common_shaders,
	utki::shared_ref<const objects> common_objects
) :
	rendering_context(std::move(rendering_context)),
	common_shaders(std::move(common_shaders)),
	common_objects(std::move(common_objects))
{}

renderer::objects::objects(const ruis::render::factory& factory) :
	empty_vertex_array(factory.make_vertex_array(
		{//
		 factory.make_vertex_buffer(utki::span<const r4::vector2<float>>())
		},
		factory.make_index_buffer(utki::span<const uint16_t>()),
		ruis::render::vertex_array::mode::triangle_strip
	)),
	quad_01_vbo(factory.make_vertex_buffer(utki::make_span(std::array<vec2, 4>{
		vec2(0, 0), //
		vec2(0, 1),
		vec2(1, 1),
		vec2(1, 0)
	}))),
	// NOTE: triangle strip is used instead of triangle fan because fan is not
	// supported by all 3d apis, e.g. Direct3D 11/12
	quad_strip_indices(factory.make_index_buffer(utki::make_span(std::array<uint16_t, 4>{0, 1, 3, 2}))),
	pos_quad_01_vao(
		factory.make_vertex_array({this->quad_01_vbo}, this->quad_strip_indices, vertex_array::mode::triangle_strip)
	),
	pos_tex_quad_01_vao(factory.make_vertex_array(
		{this->quad_01_vbo, this->quad_01_vbo},
		this->quad_strip_indices,
		vertex_array::mode::triangle_strip
	)),
	// clang-format off
	pos_tex_texture_quadrants_01_vaos(
		{
			// left-top
			factory.make_vertex_array(
				{
					this->quad_01_vbo,
					factory.make_vertex_buffer(utki::make_span(std::array<vec2, 4>{
						vec2(0, 0), //
						vec2(0, utki::half),
						vec2(utki::half, utki::half),
						vec2(utki::half, 0)
					}))
				},
				this->quad_strip_indices,
				vertex_array::mode::triangle_strip
			),
			// right-top
			factory.make_vertex_array(
				{
					this->quad_01_vbo,
					factory.make_vertex_buffer(utki::make_span(std::array<vec2, 4>{
						vec2(utki::half, 0), //
						vec2(utki::half, utki::half),
						vec2(1, utki::half),
						vec2(1, 0)
					}))
				},
				this->quad_strip_indices,
				vertex_array::mode::triangle_strip
			),
			// right-bottom
			factory.make_vertex_array(
				{
					this->quad_01_vbo,
					factory.make_vertex_buffer(utki::make_span(std::array<vec2, 4>{
						vec2(utki::half, utki::half), //
						vec2(utki::half, 1),
						vec2(1, 1),
						vec2(1, utki::half)
					}))
				},
				this->quad_strip_indices,
				vertex_array::mode::triangle_strip
			),
			// left-bottom
			factory.make_vertex_array(
				{
					this->quad_01_vbo,
					factory.make_vertex_buffer(utki::make_span(std::array<vec2, 4>{
						vec2(0, utki::half), //
						vec2(0, 1),
						vec2(utki::half, 1),
						vec2(utki::half, utki::half)
					}))
				},
				this->quad_strip_indices,
				vertex_array::mode::triangle_strip
			)
		}
	),
	// clang-format on
	white_texture(
		factory.make_texture_2d(
			[]() {
				// raster image 1 by 1 pixel
				rasterimage::image_variant imvar(
					{1, 1}, //
					rasterimage::format::rgba,
					rasterimage::depth::uint_8_bit
				);

				auto& im = imvar.get<rasterimage::format::rgba, rasterimage::depth::uint_8_bit>();
				constexpr auto opaque_white = std::remove_reference_t<decltype(im)>::pixel_type{0xff, 0xff, 0xff, 0xff};
				im[0][0] = opaque_white;
				return imvar;
			}(),
			{}
		)
	)
{}
