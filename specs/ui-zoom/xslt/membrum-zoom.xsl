<?xml version="1.0" encoding="UTF-8"?>
<!--
  membrum-zoom.xsl - the Membrum editor zoom segment button (specs/ui-zoom/plan.md section 7.7; ruled by the user
  2026-11-29). Identity transform for everything else.

    Middle column (template "EditorDefault", container origin "640, 0", size "400, 800"):
      a ZoomSegments button (100/125/150/175/200 %), unlabelled, at (8, 4), 240 x 20 (editor x 648 to 888), styled
      like Membrum's accent-framed menus, placed right after the selected-pad UIViewSwitchContainer so it draws over
      the empty top strip of both of its templates (Simple and Advanced), left of their mode toggle (x 312 to 392).
      It lives outside the switch container: one control for both views, not rebuilt by a Simple/Advanced toggle,
      and visible to the headless zoom probe (a switch container builds no template until it is attached). Nothing
      else moves. No control-tag, no session-tag, no segment-names (the steps come from the code; zoom is no
      parameter). tests/uidesc_overlaps_allowed.json accepts its overlap with the switch container.

  Apply (one element; see specs/ui-zoom/plan.md step P.1):
    npx xslt3 -xsl:specs/ui-zoom/xslt/membrum-zoom.xsl -s:plugins/membrum/resources/editor.uidesc
              -o:F:/tmp/ui-zoom/membrum/editor.uidesc
    node specs/ui-zoom/xslt/splice-block.js <uidesc> <xslt-out> <spliced>
         '<view class="UIViewSwitchContainer" origin="0, 0" size="400, 800"'
         '<view class="CSegmentButton" custom-view-name="ZoomSegments"'
-->
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="xml" indent="no" encoding="UTF-8"/>

  <xsl:template match="@*|node()">
    <xsl:copy><xsl:apply-templates select="@*|node()"/></xsl:copy>
  </xsl:template>

  <xsl:template match="template[@name='EditorDefault']/view[@origin='640, 0' and @size='400, 800']
                       /view[@class='UIViewSwitchContainer']">
    <xsl:copy><xsl:apply-templates select="@*|node()"/></xsl:copy>
    <xsl:text>&#10;        </xsl:text>
    <xsl:comment> Editor zoom (specs/ui-zoom): over the selected-pad panel's top strip, left of its mode toggle </xsl:comment>
    <xsl:text>&#10;        </xsl:text>
    <view class="CSegmentButton" custom-view-name="ZoomSegments" origin="8, 4" size="240, 20" font="label-font"
          text-color="text-secondary" text-color-highlighted="accent" frame-color="accent" frame-width="1"
          round-radius="3" transparent="true"
          tooltip="Editor zoom: 100 to 200 %. Remembered on this computer, not saved with the project."/>
  </xsl:template>
</xsl:stylesheet>
