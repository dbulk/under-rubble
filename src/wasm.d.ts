/** Where core.wasm is, built from core/ by the plugin in core/vite.ts */
declare module 'core.wasm' {
  const url: string;
  export default url;
}
