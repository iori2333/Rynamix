@Entry
@Component
struct Index {
  build() {
    Stack() {
      XComponent({ id: 'SDL_XComponent', type: XComponentType.SURFACE, libraryname: 'SDL3' })
        .id('SDL_XComponent')
        .size({ width: '100%', height: '100%' })
    }
    .size({ width: '100%', height: '100%' })
  }
}
