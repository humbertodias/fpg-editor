// Included in mod_sound.c. Freeze only tracks the debugger paused.
// Mixer positions count decoded sample frames, not wall-clock milliseconds.
extern int editor_transfer(void *, size_t);
extern int editor_match(uint32_t);
static unsigned char editor_playing[MAX_SOUND_CHANNELS + 1];
static MIX_Track *editor_track(int i) {
  return i ? channels[i - 1] : music_track;
}
void editor_freeze(int pause) {
  if (!audio_initialized || !mixer)
    return;
  MIX_LockMixer(mixer);
  for (int i = 0; i <= num_channels; i++) {
    MIX_Track *t = editor_track(i);
    if (!t)
      continue;
    if (pause) {
      editor_playing[i] = MIX_TrackPlaying(t);
      if (editor_playing[i])
        MIX_PauseTrack(t);
    } else if (editor_playing[i]) {
      MIX_ResumeTrack(t);
      editor_playing[i] = 0;
    }
  }
  MIX_UnlockMixer(mixer);
}
int editor_audio(int restore) {
  if (!editor_match(audio_initialized ? 1 : 0))
    return 0;
  if (!audio_initialized)
    return 1;
  if (!editor_match(num_channels))
    return 0;
  for (int i = 0; i <= num_channels; i++) {
    MIX_Track *t = editor_track(i);
    int state = !t || !MIX_TrackPaused(t) ? 0 : editor_playing[i] ? 1 : 2;
    if (!editor_transfer(&state, sizeof state) || state < 0 || state > 2)
      return 0;
    if (!state) {
      if (restore && t && MIX_TrackPaused(t)) {
        if (!MIX_StopTrack(t, 0))
          return 0;
        editor_playing[i] = 0;
      }
      continue;
    }
    if (!t || !MIX_GetTrackAudio(t))
      return 0;
    Sint64 frame = MIX_GetTrackPlaybackPosition(t);
    int loops = MIX_GetTrackLoops(t);
    if (!editor_transfer(&frame, sizeof frame) ||
        !editor_transfer(&loops, sizeof loops) || frame < 0 || loops < -1)
      return 0;
    if (restore) {
      if (!MIX_TrackPaused(t) && (!MIX_PlayTrack(t, 0) || !MIX_PauseTrack(t)))
        return 0;
      if (!MIX_SetTrackPlaybackPosition(t, frame) ||
          !MIX_SetTrackLoops(t, loops) ||
          MIX_GetTrackPlaybackPosition(t) != frame ||
          MIX_GetTrackLoops(t) != loops)
        return 0;
      editor_playing[i] = state == 1;
    }
  }
  return 1;
}

// Only copy the active, pointer-free union member. Reject drop,
// callback and user events instead of persisting foreign addresses.
static size_t editor_event_size(Uint32 type) {
  if (type >= SDL_EVENT_WINDOW_FIRST && type <= SDL_EVENT_WINDOW_LAST)
    return sizeof(SDL_WindowEvent);
  if (type >= SDL_EVENT_DISPLAY_FIRST && type <= SDL_EVENT_DISPLAY_LAST)
    return sizeof(SDL_DisplayEvent);
  switch (type) {
  case SDL_EVENT_KEYBOARD_ADDED:
  case SDL_EVENT_KEYBOARD_REMOVED:
    return sizeof(SDL_KeyboardDeviceEvent);
  case SDL_EVENT_MOUSE_ADDED:
  case SDL_EVENT_MOUSE_REMOVED:
    return sizeof(SDL_MouseDeviceEvent);
  case SDL_EVENT_JOYSTICK_ADDED:
  case SDL_EVENT_JOYSTICK_REMOVED:
  case SDL_EVENT_JOYSTICK_UPDATE_COMPLETE:
    return sizeof(SDL_JoyDeviceEvent);
  case SDL_EVENT_GAMEPAD_ADDED:
  case SDL_EVENT_GAMEPAD_REMOVED:
  case SDL_EVENT_GAMEPAD_REMAPPED:
  case SDL_EVENT_GAMEPAD_UPDATE_COMPLETE:
    return sizeof(SDL_GamepadDeviceEvent);
  case SDL_EVENT_JOYSTICK_BALL_MOTION:
    return sizeof(SDL_JoyBallEvent);
  case SDL_EVENT_QUIT:
    return sizeof(SDL_QuitEvent);
  case SDL_EVENT_KEY_DOWN:
  case SDL_EVENT_KEY_UP:
    return sizeof(SDL_KeyboardEvent);
  case SDL_EVENT_MOUSE_MOTION:
    return sizeof(SDL_MouseMotionEvent);
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
  case SDL_EVENT_MOUSE_BUTTON_UP:
    return sizeof(SDL_MouseButtonEvent);
  case SDL_EVENT_MOUSE_WHEEL:
    return sizeof(SDL_MouseWheelEvent);
  case SDL_EVENT_JOYSTICK_AXIS_MOTION:
    return sizeof(SDL_JoyAxisEvent);
  case SDL_EVENT_JOYSTICK_HAT_MOTION:
    return sizeof(SDL_JoyHatEvent);
  case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
  case SDL_EVENT_JOYSTICK_BUTTON_UP:
    return sizeof(SDL_JoyButtonEvent);
  case SDL_EVENT_GAMEPAD_AXIS_MOTION:
    return sizeof(SDL_GamepadAxisEvent);
  case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
  case SDL_EVENT_GAMEPAD_BUTTON_UP:
    return sizeof(SDL_GamepadButtonEvent);
  case SDL_EVENT_AUDIO_DEVICE_ADDED:
  case SDL_EVENT_AUDIO_DEVICE_REMOVED:
  case SDL_EVENT_AUDIO_DEVICE_FORMAT_CHANGED:
    return sizeof(SDL_AudioDeviceEvent);
  case SDL_EVENT_FINGER_DOWN:
  case SDL_EVENT_FINGER_UP:
  case SDL_EVENT_FINGER_MOTION:
    return sizeof(SDL_TouchFingerEvent);
  default:
    return 0;
  }
}
// SDL text events contain a borrowed pointer. Store the string separately
// and keep the replacement alive for the lifetime of the restored player.
static int editor_text(SDL_Event *e, Uint32 type, int restore) {
  e->type = type;
  int edit = type == SDL_EVENT_TEXT_EDITING;
  const char *text = edit ? e->edit.text : e->text.text;
  Uint32 id = edit ? e->edit.windowID : e->text.windowID;
  if (!editor_transfer(&e->common.timestamp, sizeof e->common.timestamp) ||
      !editor_transfer(&id, sizeof id))
    return 0;
  if (edit && (!editor_transfer(&e->edit.start, sizeof e->edit.start) ||
               !editor_transfer(&e->edit.length, sizeof e->edit.length)))
    return 0;
  unsigned len = text ? strlen(text) + 1 : 0;
  if (!editor_transfer(&len, sizeof len) || !len || len > 4096)
    return 0;
  char *bytes = restore ? malloc(len) : (char *)text;
  if (!bytes || !editor_transfer(bytes, len) || bytes[len - 1] ||
      strlen(bytes) + 1 != len)
    return 0;
  if (restore && edit) {
    e->edit.text = bytes;
    e->edit.windowID = id;
  } else if (restore) {
    e->text.text = bytes;
    e->text.windowID = id;
  }
  return 1;
}
int editor_events(int restore) {
  static SDL_Event queue[1025];
  if (!editor_match(SDL_VERSION))
    return 0;
  int ready = SDL_WasInit(SDL_INIT_EVENTS) != 0;
  if (!editor_match(ready))
    return 0;
  if (!ready)
    return 1;
  int count = restore ? 0
                      : SDL_PeepEvents(queue, 1025, SDL_PEEKEVENT,
                                       SDL_EVENT_FIRST, SDL_EVENT_LAST);
  if (!editor_transfer(&count, sizeof count) || count < 0 || count > 1024)
    return 0;
  if (restore)
    memset(queue, 0, sizeof queue);
  for (int i = 0; i < count; i++) {
    Uint32 type = queue[i].type;
    if (!editor_transfer(&type, sizeof type))
      return 0;
    if (type == SDL_EVENT_TEXT_INPUT || type == SDL_EVENT_TEXT_EDITING) {
      if (!editor_text(&queue[i], type, restore))
        return 0;
      continue;
    }
    size_t n = editor_event_size(type);
    if (!n || !editor_match(n) || !editor_transfer(&queue[i], n) ||
        queue[i].type != type)
      return 0;
  }
  if (restore) {
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    if (count && SDL_PeepEvents(queue, count, SDL_ADDEVENT, 0, 0) != count)
      return 0;
  }
  return 1;
}

void editor_channels(void) {
  if (!audio_initialized || !mixer)
    return;
  for (int i = 0; i <= num_channels; ++i) {
    MIX_Track *t = editor_track(i);
    if (!t || (!MIX_TrackPlaying(t) && !MIX_TrackPaused(t)))
      continue;
    printf("@dbg\tVAUD\t%d\t%d\t%lld\t%d\t%d\n", i - 1,
           MIX_TrackPaused(t) && !editor_playing[i],
           (long long)MIX_GetTrackPlaybackPosition(t),
           (int)(100 * MIX_GetTrackGain(t)), MIX_GetTrackLoops(t));
  }
}
