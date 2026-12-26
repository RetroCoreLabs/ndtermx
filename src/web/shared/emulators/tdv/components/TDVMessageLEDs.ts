/**
 * Manages the three message LEDs (Clear/Set/Blink) for TDV terminals.
 * Port of C# TDVMessageLEDs.
 */

import { EventEmitter } from '../../../terminal/Disposable';

export const enum TDVMessageLEDType {
  Clear = 0,
  Set = 1,
  Blink = 2,
}

/** State of one lamp */
export const enum TDVMessageLampState {
  Off = 0,
  Lit = 1,
  Blinking = 2,
}

export class TDVMessageLEDs {
  /** Lamps 1 EXP, 2 APP, 3 BSY and 4 MSG (ND-1200 5.52) */
  static readonly LAMP_COUNT = 4;

  private readonly _lamps: TDVMessageLampState[] =
    new Array(TDVMessageLEDs.LAMP_COUNT).fill(TDVMessageLampState.Off);

  /** Fired when a lamp changes */
  readonly onStateChanged = new EventEmitter<void>();

  /** The state of a lamp, 1 to 4; off for another number */
  getState(lamp: number): TDVMessageLampState {
    return this._lamps[lamp - 1] ?? TDVMessageLampState.Off;
  }

  /** Set a lamp, 1 to 4, or all of them with 0; another number changes nothing */
  setState(lamp: number, state: TDVMessageLampState): void {
    let changed = false;
    for (let i = 0; i < this._lamps.length; i++) {
      if ((lamp === 0 || lamp === i + 1) && this._lamps[i] !== state) {
        this._lamps[i] = state;
        changed = true;
      }
    }
    if (changed) this.onStateChanged.fire();
  }

  private _clearLED: boolean = false;
  private _setLED: boolean = false;
  private _blinkLED: boolean = false;

  setClearLED(state: boolean): void { this._clearLED = state; }
  setSetLED(state: boolean): void { this._setLED = state; }
  setBlinkLED(state: boolean): void { this._blinkLED = state; }

  getLEDStates(): { clear: boolean; set: boolean; blink: boolean } {
    return { clear: this._clearLED, set: this._setLED, blink: this._blinkLED };
  }

  setLED(type: TDVMessageLEDType, state: boolean): void {
    switch (type) {
      case TDVMessageLEDType.Clear: this._clearLED = state; break;
      case TDVMessageLEDType.Set: this._setLED = state; break;
      case TDVMessageLEDType.Blink: this._blinkLED = state; break;
    }
  }

  clear(): void {
    this._clearLED = false;
    this._setLED = false;
    this._blinkLED = false;
    this.setState(0, TDVMessageLampState.Off);
  }
}
