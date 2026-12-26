import { defineConfig } from 'vitest/config';

export default defineConfig({
  test: {
    include: ['tests/ui/**/*.test.ts'],
    environment: 'happy-dom',
    globals: true,
    setupFiles: ['tests/ui/setup.ts'],
  },
});
