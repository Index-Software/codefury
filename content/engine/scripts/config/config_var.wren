class CConfigVar {
  foreign static getFloat(name)
  foreign static getInt(name)
  foreign static getBool(name)
  foreign static setFloat(name, value)
  foreign static setInt(name, value)
  foreign static setBool(name, value)
  foreign static registerFloat(name, defaultValue, minValue, maxValue, help, archived)
  foreign static registerInt(name, defaultValue, minValue, maxValue, help, archived)
  foreign static registerBool(name, defaultValue, help, archived)
}