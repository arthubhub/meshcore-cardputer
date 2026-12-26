// Channel-message sender/body split and UTF-8-safe sender truncation. Included from test_drivers.cpp.
#include "../../core/drivers/ChannelMessage.h"

TEST(channel_message_keeps_utf8_sender_and_body) {
  char sender[23], body[MSG_TEXT_MAX + 1];
  channelmsg::split("Алексей: Привет, мир!", sender, sizeof(sender), body, sizeof(body));
  CHECK(!strcmp(sender, "Алексей"));
  CHECK(!strcmp(body, "Привет, мир!"));

  // 15 Cyrillic letters (30 bytes) do not fit the 23-byte sender: cut at 11 whole letters, keep the sender and body.
  channelmsg::split("АлександрПушкин: Длинное сообщение", sender, sizeof(sender), body, sizeof(body));
  CHECK(!strcmp(sender, "АлександрПу"));
  CHECK_EQ(strlen(sender), 22u);
  CHECK(!strcmp(body, "Длинное сообщение"));
  // A name exactly at the 22-byte limit is kept whole.
  channelmsg::split("АлександрПу: раз", sender, sizeof(sender), body, sizeof(body));
  CHECK(!strcmp(sender, "АлександрПу"));
  CHECK(!strcmp(body, "раз"));
  // 4-byte emoji: never leave half a code point in sender.
  channelmsg::split("😊😊😊😊😊😊: hi", sender, sizeof(sender), body, sizeof(body));
  CHECK_EQ(strlen(sender), 20u);
  CHECK(!strcmp(sender, "😊😊😊😊😊"));
  CHECK(!strcmp(body, "hi"));
  // ASCII long name is cut at the buffer limit too, and the body keeps its first separator only.
  channelmsg::split("ABCDEFGHIJKLMNOPQRSTUVW: a: b", sender, sizeof(sender), body, sizeof(body));
  CHECK(!strcmp(sender, "ABCDEFGHIJKLMNOPQRSTUV"));
  CHECK(!strcmp(body, "a: b"));
  // No separator: the whole message is the body and there is no sender.
  channelmsg::split("просто текст", sender, sizeof(sender), body, sizeof(body));
  CHECK_EQ(sender[0], 0);
  CHECK(!strcmp(body, "просто текст"));
  // The bounded copy at the heart of split: no partial character at the end of a short destination.
  char cut[4];
  utf8CopyN(cut, sizeof(cut), "éé", 4);
  CHECK(!strcmp(cut, "é"));
}
