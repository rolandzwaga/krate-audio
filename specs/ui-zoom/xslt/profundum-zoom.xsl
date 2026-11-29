<?xml version="1.0" encoding="UTF-8"?>
<!--
  profundum-zoom.xsl - the Profundum migration to the shared editor zoom (specs/ui-zoom/plan.md section 7.9; rulings
  R6-R9, header re-pack ruled by the user 2026-11-29). Identity transform for everything else.

    1. Both zoom segment buttons (uidesc-label zoom-header and zoom-settings) become the shared "ZoomSegments" custom
       view: custom-view-name added, session-tag and segment-names dropped (the five steps come from the code; zoom is
       no parameter and no session tag), new tooltips. Their size stays (R7: five cells in the same width).
    2. Header re-pack (R9): the MAIN / ADVANCED page strip narrows 200 -> 150; the ZOOM label and the header zoom move
       from x 780 to x 726, so the zoom ends at x 894, inside the 900 px still on screen at 200 %.
    3. The file's opening comment describes the new zoom.

  Apply (two elements; see specs/ui-zoom/plan.md step P.1; the comment is outside them, see the plan):
    npx xslt3 -xsl:specs/ui-zoom/xslt/profundum-zoom.xsl -s:plugins/profundum/resources/editor.uidesc
              -o:F:/tmp/ui-zoom/profundum/editor.uidesc
    node specs/ui-zoom/xslt/splice-block.js <uidesc> <xslt-out> <step1> '<view class="CViewContainer" uidesc-label="header"'
    node specs/ui-zoom/xslt/splice-block.js <step1> <xslt-out> <step2>
         '<view class="CSegmentButton" uidesc-label="zoom-settings"'
-->
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="xml" indent="no" encoding="UTF-8"/>

  <xsl:template match="@*|node()">
    <xsl:copy><xsl:apply-templates select="@*|node()"/></xsl:copy>
  </xsl:template>

  <!-- 3. The opening comment. -->
  <xsl:template match="/vstgui-ui-description/comment()[contains(., 'session tag 9300')]">
    <xsl:comment select="replace(., 'zoom 100 / 125 / 150 / 200 % through the UI-only\s+zoom segments \(session tag 9300, header and SETTINGS, ruled 2026-10-23\)\.',
                                 'editor zoom 100 to 200 % through the shared ZoomSegments&#10;       (specs/ui-zoom; header and SETTINGS, ruled 2026-10-23; remembered per computer).')"/>
  </xsl:template>

  <!-- 1. The two zoom controls. -->
  <xsl:template match="view[@uidesc-label = ('zoom-header', 'zoom-settings')]">
    <xsl:copy>
      <xsl:for-each select="@*">
        <xsl:choose>
          <xsl:when test="name() = ('session-tag', 'segment-names')"/>
          <xsl:when test="name() = 'uidesc-label'">
            <xsl:copy/>
            <xsl:attribute name="custom-view-name" select="'ZoomSegments'"/>
          </xsl:when>
          <xsl:when test="name() = 'origin' and ../@uidesc-label = 'zoom-header'">
            <xsl:attribute name="origin" select="'726, 24'"/>
          </xsl:when>
          <xsl:when test="name() = 'tooltip'">
            <xsl:attribute name="tooltip" select="if (../@uidesc-label = 'zoom-header')
              then 'Editor zoom: 100 to 200 %. Remembered on this computer, not saved with the project.'
              else 'Window size: 100 to 200 %. Remembered on this computer, not saved with the project.'"/>
          </xsl:when>
          <xsl:otherwise><xsl:copy/></xsl:otherwise>
        </xsl:choose>
      </xsl:for-each>
      <xsl:apply-templates select="node()"/>
    </xsl:copy>
  </xsl:template>

  <!-- 2. The header re-pack. -->
  <xsl:template match="view[@uidesc-label = 'header']/view[@uidesc-label = 'page-strip']/@size">
    <xsl:attribute name="size" select="'150, 24'"/>
  </xsl:template>
  <xsl:template match="view[@uidesc-label = 'header']/view[@class = 'CTextLabel' and @title = 'ZOOM']/@origin">
    <xsl:attribute name="origin" select="'726, 4'"/>
  </xsl:template>
</xsl:stylesheet>
