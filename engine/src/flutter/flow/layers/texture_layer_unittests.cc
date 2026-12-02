// Copyright 2013 The Flutter Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "flutter/flow/layers/texture_layer.h"

#include "flutter/flow/testing/diff_context_test.h"
#include "flutter/flow/testing/layer_test.h"
#include "flutter/flow/testing/mock_layer.h"
#include "flutter/flow/testing/mock_texture.h"
#include "flutter/fml/macros.h"
#include "flutter/testing/display_list_testing.h"

namespace flutter {
namespace testing {

using TextureLayerTest = LayerTest;

TEST_F(TextureLayerTest, InvalidTexture) {
  const DlPoint layer_offset = DlPoint(0.0f, 0.0f);
  const DlSize layer_size = DlSize(8.0f, 8.0f);
  auto layer = std::make_shared<TextureLayer>(
      layer_offset, layer_size, 0, false, DlImageSampling::kNearestNeighbor);

  layer->Preroll(preroll_context());
  EXPECT_EQ(layer->paint_bounds(),
            DlRect::MakeOriginSize(layer_offset, layer_size));
  EXPECT_TRUE(layer->needs_painting(paint_context()));

  layer->Paint(display_list_paint_context());
  EXPECT_TRUE(display_list()->Equals(DisplayList()));
}

#ifndef NDEBUG
TEST_F(TextureLayerTest, PaintingEmptyLayerDies) {
  const DlPoint layer_offset = DlPoint(0.0f, 0.0f);
  const DlSize layer_size = DlSize(0.0f, 0.0f);
  const int64_t texture_id = 0;
  auto mock_texture = std::make_shared<MockTexture>(texture_id);
  auto layer =
      std::make_shared<TextureLayer>(layer_offset, layer_size, texture_id,
                                     false, DlImageSampling::kNearestNeighbor);

  // Ensure the texture is located by the Layer.
  preroll_context()->texture_registry->RegisterTexture(mock_texture);

  layer->Preroll(preroll_context());
  EXPECT_EQ(layer->paint_bounds(), DlRect());
  EXPECT_FALSE(layer->needs_painting(paint_context()));

  EXPECT_DEATH_IF_SUPPORTED(layer->Paint(paint_context()),
                            "needs_painting\\(context\\)");
}

TEST_F(TextureLayerTest, PaintBeforePrerollDies) {
  const DlPoint layer_offset = DlPoint(0.0f, 0.0f);
  const DlSize layer_size = DlSize(8.0f, 8.0f);
  const int64_t texture_id = 0;
  auto mock_texture = std::make_shared<MockTexture>(texture_id);
  auto layer = std::make_shared<TextureLayer>(
      layer_offset, layer_size, texture_id, false, DlImageSampling::kLinear);

  // Ensure the texture is located by the Layer.
  preroll_context()->texture_registry->RegisterTexture(mock_texture);

  EXPECT_DEATH_IF_SUPPORTED(layer->Paint(paint_context()),
                            "needs_painting\\(context\\)");
}
#endif

TEST_F(TextureLayerTest, PaintingWithLinearSampling) {
  const DlPoint layer_offset = DlPoint(0.0f, 0.0f);
  const DlSize layer_size = DlSize(8.0f, 8.0f);
  const DlRect layer_bounds = DlRect::MakeOriginSize(layer_offset, layer_size);
  const int64_t texture_id = 0;
  const auto texture_image = MockTexture::MakeTestTexture(20, 20, 5);
  auto mock_texture = std::make_shared<MockTexture>(texture_id, texture_image);
  auto layer = std::make_shared<TextureLayer>(
      layer_offset, layer_size, texture_id, false, DlImageSampling::kLinear);

  // Ensure the texture is located by the Layer.
  preroll_context()->texture_registry->RegisterTexture(mock_texture);

  layer->Preroll(preroll_context());
  EXPECT_EQ(layer->paint_bounds(), layer_bounds);
  EXPECT_TRUE(layer->needs_painting(paint_context()));

  layer->Paint(display_list_paint_context());
  DisplayListBuilder expected_builder;
  /* (Texture)layer::Paint */ {
    expected_builder.DrawImageRect(texture_image, layer_bounds,
                                   DlImageSampling::kLinear);
  }
  EXPECT_TRUE(DisplayListsEQ_Verbose(display_list(), expected_builder.Build()));
}

using TextureLayerDiffTest = DiffContextTest;

TEST_F(TextureLayerDiffTest, TextureInRetainedLayer) {
  MockLayerTree tree1;
  auto container = std::make_shared<ContainerLayer>();
  tree1.root()->Add(container);
  auto layer = std::make_shared<TextureLayer>(DlPoint(), DlSize(100, 100), 0,
                                              false, DlImageSampling::kLinear);
  container->Add(layer);

  MockLayerTree tree2;
  tree2.root()->Add(container);  // retained layer

  auto damage = DiffLayerTree(tree1, MockLayerTree());
  EXPECT_EQ(damage.frame_damage, DlIRect::MakeLTRB(0, 0, 100, 100));

  damage = DiffLayerTree(tree2, tree1);
  EXPECT_EQ(damage.frame_damage, DlIRect::MakeLTRB(0, 0, 100, 100));
}

TEST_F(TextureLayerDiffTest, TextureWithoutNewFrameAddsNoDamage) {
  const DlSize size(100, 100);
  auto texture =
      std::make_shared<MockTexture>(0, MockTexture::MakeTestTexture(20, 20, 5));
  texture_registry()->RegisterTexture(texture);
  auto diff = [&](MockLayerTree& tree, const MockLayerTree& old) {
    return DiffLayerTree(tree, old, DlIRect(), 0, 0, true, false,
                         texture_registry().get());
  };
  auto paint = [&](TextureLayer& layer) {
    layer.Preroll(preroll_context());
    layer.Paint(display_list_paint_context());
  };

  MockLayerTree tree1;
  auto layer1 = std::make_shared<TextureLayer>(DlPoint(), size, 0, false,
                                               DlImageSampling::kLinear);
  tree1.root()->Add(layer1);
  EXPECT_EQ(diff(tree1, MockLayerTree()).frame_damage,
            DlIRect::MakeLTRB(0, 0, 100, 100));
  paint(*layer1);

  // A rebuilt layer showing the same texture frame: nothing to repaint.
  MockLayerTree tree2;
  auto layer2 = std::make_shared<TextureLayer>(DlPoint(), size, 0, false,
                                               DlImageSampling::kLinear);
  tree2.root()->Add(layer2);
  EXPECT_TRUE(diff(tree2, tree1).frame_damage.IsEmpty());

  // The same (retained) layer redrawn: nothing to repaint either.
  MockLayerTree tree3;
  tree3.root()->Add(layer1);
  EXPECT_TRUE(diff(tree3, tree1).frame_damage.IsEmpty());

  // A new texture frame damages the layer.
  texture->IncrementFrameGeneration();
  MockLayerTree tree4;
  tree4.root()->Add(layer1);
  EXPECT_EQ(diff(tree4, tree1).frame_damage,
            DlIRect::MakeLTRB(0, 0, 100, 100));

  // Painting that frame makes it current again.
  paint(*layer1);
  MockLayerTree tree5;
  tree5.root()->Add(layer1);
  EXPECT_TRUE(diff(tree5, tree4).frame_damage.IsEmpty());

  // Moving the layer damages it even without a new frame.
  MockLayerTree tree6;
  tree6.root()->Add(std::make_shared<TextureLayer>(
      DlPoint(10, 0), size, 0, false, DlImageSampling::kLinear));
  EXPECT_EQ(diff(tree6, tree5).frame_damage,
            DlIRect::MakeLTRB(0, 0, 110, 100));
}

TEST_F(TextureLayerTest, OpacityInheritance) {
  const DlPoint layer_offset = DlPoint();
  const DlSize layer_size = DlSize(8.0f, 8.0f);
  const DlRect layer_bounds = DlRect::MakeOriginSize(layer_offset, layer_size);
  const int64_t texture_id = 0;
  const auto texture_image = MockTexture::MakeTestTexture(20, 20, 5);
  auto mock_texture = std::make_shared<MockTexture>(texture_id, texture_image);
  uint8_t alpha = 0x7f;
  auto texture_layer = std::make_shared<TextureLayer>(
      layer_offset, layer_size, texture_id, false, DlImageSampling::kLinear);
  auto layer = std::make_shared<OpacityLayer>(alpha, DlPoint());
  layer->Add(texture_layer);

  // Ensure the texture is located by the Layer.
  PrerollContext* context = preroll_context();
  context->texture_registry->RegisterTexture(mock_texture);

  // The texture layer always reports opacity compatibility.
  texture_layer->Preroll(context);
  EXPECT_EQ(context->renderable_state_flags,
            LayerStateStack::kCallerCanApplyOpacity);

  // Reset has_texture_layer since it is not supposed to be sent as we
  // descend a tree in Preroll, but it was set by the previous test.
  context->has_texture_layer = false;
  layer->Preroll(context);
  EXPECT_EQ(context->renderable_state_flags,
            LayerStateStack::kCallerCanApplyOpacity);

  DlPaint texture_paint;
  texture_paint.setAntiAlias(false);
  texture_paint.setAlpha(alpha);

  layer->Paint(display_list_paint_context());
  DisplayListBuilder expected_builder;
  /* (Opacity)layer::Paint */ {
    expected_builder.Save();
    {
      /* texture_layer::Paint */ {
        expected_builder.DrawImageRect(texture_image, layer_bounds,
                                       DlImageSampling::kLinear,
                                       &texture_paint);
      }
    }
    expected_builder.Restore();
  }
  EXPECT_TRUE(DisplayListsEQ_Verbose(display_list(), expected_builder.Build()));
}

}  // namespace testing
}  // namespace flutter
