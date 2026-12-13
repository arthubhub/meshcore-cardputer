// GPS track recording (MAP-1, batch F1). Included from test_drivers.cpp.
#include "../../core/drivers/GpxTrack.h"

TEST(gpx_text_and_valid_file_after_each_point) {
  char t[32];
  gpx::isoTime(0, t, sizeof(t));
  CHECK(!strcmp(t, "1970-01-01T00:00:00Z"));
  gpx::isoTime(1793541600, t, sizeof(t));
  CHECK(!strcmp(t, "2026-11-01T14:00:00Z"));
  gpx::isoTime(951782400, t, sizeof(t));          // 2000-02-29, a leap day
  CHECK(!strcmp(t, "2000-02-29T00:00:00Z"));
  char e[64];
  gpx::escapeXml("Tom & \"Zoé\" <b>", e, sizeof(e));
  CHECK(!strcmp(e, "Tom &amp; &quot;Zoé&quot; &lt;b&gt;"));
  MemoryStorage sd;
  GpxFile f;
  CHECK(f.begin(&sd, "/tracks/a.gpx", "Walk & talk"));
  auto content = [&]() {
    const auto& v = sd.files["/tracks/a.gpx"];
    return std::string(v.begin(), v.end());
  };
  auto valid = [&](const std::string& s) {   // well formed enough: one header, closed, as many trkpt opened as closed
    size_t open = 0, close = 0, p = 0;
    while ((p = s.find("<trkpt ", p)) != std::string::npos) { open++; p++; }
    p = 0;
    while ((p = s.find("</trkpt>", p)) != std::string::npos) { close++; p++; }
    return s.rfind("</trkseg></trk></gpx>\n") == s.size() - 22 && open == close && s.find("Walk &amp; talk") != std::string::npos;
  };
  CHECK(valid(content()));
  CHECK(f.add(47.218400, -1.553600, true, 12.5f, 1793541600));
  CHECK(valid(content()));
  CHECK(f.add(47.218500, -1.553700, false, 0, 1793541610));
  const std::string s = content();
  CHECK(valid(s));
  CHECK(s.find("<trkpt lat=\"47.218400\" lon=\"-1.553600\"><ele>12.5</ele><time>2026-11-01T14:00:00Z</time></trkpt>") != std::string::npos);
  CHECK(s.find("<trkpt lat=\"47.218500\" lon=\"-1.553700\"><time>2026-11-01T14:00:10Z</time></trkpt>") != std::string::npos);
  // A card removed: begin and add fail, nothing crashes
  GpxFile none;
  CHECK(!none.begin(nullptr, "/x.gpx", "x") && !none.add(1, 2, false, 0, 3));
}

TEST(track_recorder_spacing) {
  TrackRecorder r;
  CHECK(!r.due(47, -1, 0));
  r.start();
  CHECK(r.due(47, -1, 0));
  r.added(47, -1, 0);
  const double m = 1.0 / 111320;   // about one metre of latitude
  CHECK(!r.due(47 + 5 * m, -1, 5000));        // 5 m: not yet
  CHECK(!r.due(47 + 12 * m, -1, 2000));       // 12 m but 2 s: not yet
  CHECK(r.due(47 + 12 * m, -1, 4000));
  r.added(47 + 12 * m, -1, 4000);
  CHECK(!r.due(47 + 16 * m, -1, 20000));      // 4 m in 16 s: slow, waits
  CHECK(r.due(47 + 16 * m, -1, 34000));       // ...30 s later it goes
  CHECK(!r.due(48, -1, 36000));               // a 100 km jump: skipped
  CHECK(r.points() == 2 && r.distanceM() > 11 && r.distanceM() < 13);
  r.stop();
  CHECK(!r.due(47.1, -1, 100000));
}

TEST(map_points_keep_the_shape) {
  MapPoints p;
  for (int i = 0; i < MapPoints::MAX; i++) p.add(47 + i * 1e-4, -1.5, true, 5);
  CHECK_EQ(p.count(), MapPoints::MAX);
  p.add(48, -1.5, false, -12.25f);   // full: halved, then this one
  CHECK(p.count() <= MapPoints::MAX / 2 + 2 && p.count() > MapPoints::MAX / 2 - 2);
  CHECK(fabs(p.at(0).lat - 47.0f) < 1e-4);                        // the start stays
  CHECK(fabs(p.at(p.count() - 2).lat - (47 + 255e-4f)) < 1e-4);   // so does the previous end
  CHECK(p.at(p.count() - 1).lat == 48.0f && !p.at(p.count() - 1).ok && p.at(p.count() - 1).snrX4 == -49);
  for (int i = 0; i < 5000; i++) p.add(47, -1, true, 300);   // many more, a huge SNR: bounded
  CHECK(p.count() <= MapPoints::MAX && p.at(p.count() - 1).snrX4 == 127);
  p.clear();
  CHECK_EQ(p.count(), 0);
}
