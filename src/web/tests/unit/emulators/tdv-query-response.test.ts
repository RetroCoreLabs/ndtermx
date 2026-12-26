import { describe, it, expect } from 'vitest';
import { TDV2215Emulator } from '../../../shared/emulators/tdv/TDV2215Emulator';
import { TDV2200Emulator } from '../../../shared/emulators/tdv/TDV2200Emulator';
import { ND1200Emulator } from '../../../shared/emulators/tdv/ND1200Emulator';
import { encode, collectResponses, decodeResponse } from '../../helpers/test-emulator';

describe('TDV Query/Response', () => {
  describe('TDV2215 queries', () => {
    function create(): TDV2215Emulator { return new TDV2215Emulator(80, 24); }

    it('primary DA should return TDV2215 response', () => {
      const emu = create();
      const responses = collectResponses(emu);
      emu.processData(encode('\x1b[c'));
      expect(responses.length).toBe(1);
      expect(decodeResponse(responses[0])).toBe('\x1b[?1;2c');
    });

    it('primary DA in 2115 mode should return 2115 response', () => {
      const emu = create();
      emu.processData(encode('\x1b[?40h')); // Enable 2115 mode
      const responses = collectResponses(emu);
      emu.processData(encode('\x1b[c'));
      expect(decodeResponse(responses[0])).toBe('\x1b[?1;0c');
    });

    it('secondary DA should return model 115', () => {
      const emu = create();
      const responses = collectResponses(emu);
      emu.processData(encode('\x1b[>c'));
      expect(decodeResponse(responses[0])).toBe('\x1b[>115;0;0c');
    });

    it('DSR (5n) should return OK', () => {
      const emu = create();
      const responses = collectResponses(emu);
      emu.processData(encode('\x1b[5n'));
      expect(decodeResponse(responses[0])).toBe('\x1b[0n');
    });

    it('CPR (6n) should return cursor position', () => {
      const emu = create();
      emu.processData(encode('\x1b[5;10H')); // Move to row 5, col 10
      const responses = collectResponses(emu);
      emu.processData(encode('\x1b[6n'));
      expect(decodeResponse(responses[0])).toBe('\x1b[5;10R');
    });

    it('CPR should report 1,1 when at home', () => {
      const emu = create();
      const responses = collectResponses(emu);
      emu.processData(encode('\x1b[6n'));
      expect(decodeResponse(responses[0])).toBe('\x1b[1;1R');
    });

    it('ESC Z should return terminal identification', () => {
      const emu = create();
      const responses = collectResponses(emu);
      emu.processData(encode('\x1bZ'));
      expect(decodeResponse(responses[0])).toBe('\x1b[?1;2c');
    });

    it('ESC Z in 2115 mode should return 2115 identification', () => {
      const emu = create();
      emu.processData(encode('\x1b[?40h'));
      const responses = collectResponses(emu);
      emu.processData(encode('\x1bZ'));
      expect(decodeResponse(responses[0])).toBe('\x1b[?1;0c');
    });

    // TerminalEmulatorBase.cs GetPrivateModeState of the C# emulator: DEC's mode numbers
    it.each([
      ['\x1b[?6h', 6, 1], ['', 6, 2], ['', 7, 1], ['\x1b[?25l', 25, 2], ['\x1b[?47h', 47, 1],
      ['\x1b[?5h', 5, 1], ['\x1b[5 q', 12, 1], ['\x1b[2 q', 12, 2], ['', 1, 2], ['', 1048, 2],
      ['\x1b[?67h', 67, 0], ['\x1b[?68h', 68, 0],
    ])('DECRQM after %j for mode %i answers %i', (text, mode, value) => {
      const emu = create();
      emu.processData(encode(text as string));
      const responses = collectResponses(emu);
      emu.processData(encode(`\x1b[?${mode}$p`));
      expect(decodeResponse(responses[0])).toBe(`\x1b[?${mode};${value}$y`);
      responses.length = 0;
      emu.processData(encode(`\x1b[?${mode}$y`));
      expect(responses.length).toBe(0);
    });

    it('DECRQM for unknown mode returns 0', () => {
      const emu = create();
      const responses = collectResponses(emu);
      emu.processData(encode('\x1b[?999$p'));
      expect(decodeResponse(responses[0])).toBe('\x1b[?999;0$y');
    });
  });

  describe('TDV2200 queries', () => {
    function create(): TDV2200Emulator { return new TDV2200Emulator(80, 24); }

    it('primary DA should be answered by the ND-1200 type', () => {
      const emu = new ND1200Emulator(80, 24);
      const responses = collectResponses(emu);
      emu.processData(encode('\x1b[c'));
      expect(decodeResponse(responses[0])).toBe('\x1b[?220;0c');
    });

    it('primary DA and ESC Z have no answer (measured, B-csi-c, B-esc-Z)', () => {
      const emu = create();
      const responses = collectResponses(emu);
      emu.processData(encode('\x1b[c\x1bZ'));
      expect(responses).toEqual([]);
    });

    it('secondary DA should return model 220', () => {
      const emu = create();
      const responses = collectResponses(emu);
      emu.processData(encode('\x1b[>c'));
      expect(decodeResponse(responses[0])).toBe('\x1b[>220;0;0c');
    });

    it('DSR 5 has no answer (2215 8.7: 6 only)', () => {
      const emu = create();
      const responses = collectResponses(emu);
      emu.processData(encode('\x1b[5n'));
      expect(responses).toEqual([]);
    });

    it('CPR should return cursor position', () => {
      const emu = create();
      emu.processData(encode('\x1b[10;20H'));
      const responses = collectResponses(emu);
      emu.processData(encode('\x1b[6n'));
      expect(decodeResponse(responses[0])).toBe('\x1b[10;20R');
    });

    it('ESC Z with answersWho on answers as a VT100', () => {
      const emu = create();
      emu.answersWho = true;
      const responses = collectResponses(emu);
      emu.processData(encode('\x1bZ'));
      expect(decodeResponse(responses[0])).toBe('\x1b[?1;2c');
    });

    it('ESC Z in 2115 mode has no answer', () => {
      const emu = create();
      emu.answersWho = true;
      emu.processData(encode('\x1b[?40h'));
      const responses = collectResponses(emu);
      emu.processData(encode('\x1bZ'));
      expect(responses).toEqual([]);
    });

    it('DECRQM for 2115 compat mode (40) is not recognised', () => {
      const emu = create();
      const responses = collectResponses(emu);
      emu.processData(encode('\x1b[?40$p'));
      expect(decodeResponse(responses[0])).toBe('\x1b[?40;0$y');
    });
  });

  describe('onResponseReady event', () => {
    it('should fire onResponseReady for TDV2215 queries', () => {
      const emu = new TDV2215Emulator(80, 24);
      const events: string[] = [];
      emu.onResponseReady.on((response) => events.push(response));
      emu.processData(encode('\x1b[c'));
      expect(events.length).toBe(1);
      expect(events[0]).toBe('\x1b[?1;2c');
    });

    it('should fire onResponseReady for TDV2200 queries', () => {
      const emu = new TDV2200Emulator(80, 24);
      const events: string[] = [];
      emu.onResponseReady.on((response) => events.push(response));
      emu.processData(encode('\x1b[7;9H\x1b[6n'));
      expect(events.length).toBe(1);
      expect(events[0]).toBe('\x1b[07;09R');
    });

    it('should fire for CPR', () => {
      const emu = new TDV2215Emulator(80, 24);
      emu.processData(encode('\x1b[5;10H'));
      const events: string[] = [];
      emu.onResponseReady.on((response) => events.push(response));
      emu.processData(encode('\x1b[6n'));
      expect(events[0]).toBe('\x1b[5;10R');
    });

    it('should fire for DSR 6', () => {
      const emu = new TDV2200Emulator(80, 24);
      const events: string[] = [];
      emu.onResponseReady.on((response) => events.push(response));
      emu.processData(encode('\x1b[6n'));
      expect(events[0]).toBe('\x1b[01;01R');
    });

    it('should fire for ESC Z with answersWho on', () => {
      const emu = new TDV2200Emulator(80, 24);
      emu.answersWho = true;
      const events: string[] = [];
      emu.onResponseReady.on((response) => events.push(response));
      emu.processData(encode('\x1bZ'));
      expect(events[0]).toBe('\x1b[?1;2c');
    });
  });
});
