class WidgetLayoutMode_t {
  foreign static None
  foreign static Vertical
  foreign static Horizontal
}

class WidgetSizeMode_t {
  foreign static Reference
  foreign static ExactPixels
  foreign static FitContent
}

class WidgetAlign_t {
  foreign static Left
  foreign static Center
  foreign static Right
}

foreign class CWidget {
  foreign construct new()

  foreign addChild(child)
  foreign removeChild(child)
  foreign removeFromParent()
  foreign getChildCount()
  foreign getChild(index)
  foreign getParent()
  foreign findByName(name)

  foreign setVisible(isVisible)
  foreign getVisible()
  foreign setEnabled(isEnabled)
  foreign getEnabled()
  foreign setFocusable(isFocusable)
  foreign isFocusable()
  foreign setIgnorePointer(ignore)
  foreign isIgnorePointer()
  foreign setClipChildren(clip)
  foreign isClipChildren()
  foreign setUseSafeArea(useSafeArea)
  foreign isUseSafeArea()

  foreign setAnchorMin(x, y)
  foreign getAnchorMinX()
  foreign getAnchorMinY()
  foreign setAnchorMax(x, y)
  foreign getAnchorMaxX()
  foreign getAnchorMaxY()
  foreign setPivot(x, y)
  foreign getPivotX()
  foreign getPivotY()
  foreign setSize(width, height)
  foreign getSizeX()
  foreign getSizeY()
  foreign setSizeMode(mode)
  foreign getSizeMode()
  foreign setOffsetMin(x, y)
  foreign getOffsetMinX()
  foreign getOffsetMinY()
  foreign setOffsetMax(x, y)
  foreign getOffsetMaxX()
  foreign getOffsetMaxY()

  foreign getRectX()
  foreign getRectY()
  foreign getRectWidth()
  foreign getRectHeight()

  foreign setLayoutMode(mode)
  foreign getLayoutMode()
  foreign setPadding(left, bottom, right, top)
  foreign getPaddingLeft()
  foreign getPaddingBottom()
  foreign getPaddingRight()
  foreign getPaddingTop()
  foreign setSpacing(spacing)
  foreign getSpacing()
  foreign setLayoutAlign(align)
  foreign getLayoutAlign()
  foreign isFocused()
  foreign isHovered()
  foreign setWorldAnchor(entity, offset)
  foreign setWorldAnchorOffset(offset)
  foreign clearWorldAnchor()
  foreign isWorldAnchored()
  foreign getWorldAnchorEntity()
  foreign getWorldAnchorOffset()
  foreign setWorldHeight(height)
  foreign getWorldHeight()
}