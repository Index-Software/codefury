class AssetLoadState_t {
  foreign static Unloaded
  foreign static Loading
  foreign static Loaded
  foreign static Failed
}

foreign class CModel {
  foreign static loadFromFile(path)
  foreign static loadAsync(path)
  foreign getLoadState
  foreign getMaterialCount
  foreign getMaterialName(index)
  foreign getAABBCenter
  foreign getAABBExtent
  foreign setBounds(center, extent)
}